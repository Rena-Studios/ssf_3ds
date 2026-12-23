// Background music: Ogg Vorbis streamed from the romfs to one DSP channel.
// A thread decodes into a ring of wave buffers, woken by the DSP each time
// one of them has been played. It also opens the new tracks: reading a track's
// setup header takes long enough to hold a frame of the game back. On the
// Old 3DS it runs on the second core, on the New 3DS on the third one.
#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "music.h"

#define STB_VORBIS_NO_PUSHDATA_API
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "stb_vorbis.c"
#pragma GCC diagnostic pop

#define CHANNEL 0
#define RATE 32000
#define BUFFERS 3
#define FRAMES 4096 // per buffer, ~0.13 s

static bool ready;
static Thread thread;
static LightEvent wake;
static LightLock lock;
static volatile bool quit;

static ndspWaveBuf waveBufs[BUFFERS];
static bool muted;
static float volume = 1;
void musicMute(bool on);
static s16 *samples;

static stb_vorbis *vorbis;
static bool inIntro;
#define PATH_SIZE 64
static char repeatPath[PATH_SIZE]; // "": none

// the next track to open (musicPlay), taken by the thread
static struct {
	char intro[PATH_SIZE], repeat[PATH_SIZE]; // copies: the caller's may be gone by then
	float seconds;
	bool on;
} req;
static bool opening; // the thread is reading a track's header, without the lock
static int stops; // musicStop() calls: a track opened before one is dropped

// stdio's default buffer makes the romfs read a track's setup header (its
// codebooks) a few hundred bytes at a time, each read a request to the FS
// service: with a bigger one, a track opens several times faster
#define FILE_BUFFER (32 * 1024)
static stb_vorbis *openFile(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	setvbuf(f, NULL, _IOFBF, FILE_BUFFER);
	int err;
	stb_vorbis *v = stb_vorbis_open_file(f, 1, &err, NULL);
	if (!v)
		fclose(f);
	return v;
}

// the loop of a track with an intro, opened with it: switching to it at the
// end of the intro is then instant (opening it there, with the lock held, kept
// the game waiting on the lock for as long)
static stb_vorbis *loopNext;

static void closeTrack(void)
{
	if (vorbis)
		stb_vorbis_close(vorbis);
	vorbis = NULL;
	if (loopNext)
		stb_vorbis_close(loopNext);
	loopNext = NULL;
}

static bool openTrack(const char *path)
{
	closeTrack();
	vorbis = path && *path ? openFile(path) : NULL;
	return vorbis != NULL;
}

// frames already decoded into each buffer that isn't queued yet
static int partFrames[BUFFERS];

// Decode up to `count` more frames into a free buffer, and queue it once it
// is full: the intro runs into the loop, the loop starts over at its end
static void fillPart(int i, int count)
{
	ndspWaveBuf *wb = &waveBufs[i];
	s16 *out = wb->data_pcm16;
	int done = partFrames[i], end = done + count, empty = 0;
	if (end > FRAMES)
		end = FRAMES;
	while (vorbis && done < end && empty < 2) {
		int n = stb_vorbis_get_samples_short_interleaved(vorbis, 2, out + done * 2, (end - done) * 2);
		done += n;
		if (n > 0) {
			empty = 0;
			continue;
		}
		empty++;
		if (inIntro) {
			inIntro = false;
			if (loopNext) {
				stb_vorbis_close(vorbis);
				vorbis = loopNext;
				loopNext = NULL;
			} else {
				openTrack(repeatPath);
			}
		} else {
			stb_vorbis_seek_start(vorbis);
		}
	}
	partFrames[i] = done;
	if (done == 0)
		return; // nothing to play: the buffer stays free
	if (done < FRAMES && vorbis && empty < 2)
		return; // more to decode next time
	if (done < FRAMES)
		memset(out + done * 2, 0, (FRAMES - done) * 4);
	partFrames[i] = 0;
	wb->nsamples = FRAMES;
	DSP_FlushDataCache(out, FRAMES * 4);
	ndspChnWaveBufAdd(CHANNEL, wb);
}

static bool bufferFree(int i)
{
	return waveBufs[i].status == NDSP_WBUF_FREE || waveBufs[i].status == NDSP_WBUF_DONE;
}

// the thread opens the track asked for, while the old one still plays, so going
// from one to the other leaves no gap (bgsong.stop() then start())
static void openRequest(void)
{
	char intro[PATH_SIZE], repeat[PATH_SIZE];
	strcpy(intro, req.intro);
	strcpy(repeat, req.repeat);
	float seconds = req.seconds;
	int stopsBefore = stops;
	req.on = false;
	opening = true;
	LightLock_Unlock(&lock);
	stb_vorbis *next = *intro ? openFile(intro) : NULL;
	bool hasIntro = next != NULL;
	if (!next && *repeat)
		next = openFile(repeat);
	if (next && seconds > 0)
		stb_vorbis_seek(next, (unsigned)(seconds * stb_vorbis_get_info(next).sample_rate));
	stb_vorbis *loop = hasIntro && *repeat ? openFile(repeat) : NULL;
	LightLock_Lock(&lock);
	opening = false;
	if (req.on || stops != stopsBefore) { // asked for something else meanwhile
		if (next)
			stb_vorbis_close(next);
		if (loop)
			stb_vorbis_close(loop);
		return;
	}
	ndspChnWaveBufClear(CHANNEL);
	for (int i = 0; i < BUFFERS; i++) {
		waveBufs[i].status = NDSP_WBUF_DONE;
		partFrames[i] = 0;
	}
	closeTrack();
	vorbis = next;
	loopNext = loop;
	strcpy(repeatPath, repeat);
	inIntro = hasIntro;
	fillPart(0, FRAMES);
}

static void request(const char *intro, const char *repeat, float seconds)
{
	LightLock_Lock(&lock);
	snprintf(req.intro, PATH_SIZE, "%s", intro ? intro : "");
	snprintf(req.repeat, PATH_SIZE, "%s", repeat ? repeat : "");
	req.seconds = seconds;
	req.on = intro || repeat;
	LightLock_Unlock(&lock);
	LightEvent_Signal(&wake);
}

// A chunk at a time: when a full buffer is already waiting to be played, the
// thread sleeps between chunks so that a new track (three buffers to decode
// at once) doesn't hold the game back for several frames
#define CHUNK 1024
static void decodeThread(void *arg)
{
	(void)arg;
	while (!quit) {
		LightEvent_Wait(&wake);
		while (!quit) {
			LightLock_Lock(&lock);
			if (req.on) {
				openRequest();
				LightLock_Unlock(&lock);
				continue;
			}
			int freeBuf = -1, queued = 0;
			for (int i = 0; i < BUFFERS; i++) {
				if (bufferFree(i)) {
					if (freeBuf < 0)
						freeBuf = i;
				} else {
					queued++;
				}
			}
			if (freeBuf < 0 || !vorbis) {
				LightLock_Unlock(&lock);
				break;
			}
			int before = partFrames[freeBuf];
			fillPart(freeBuf, queued > 0 ? CHUNK : FRAMES);
			bool stuck = partFrames[freeBuf] == before && bufferFree(freeBuf);
			LightLock_Unlock(&lock);
			if (stuck)
				break;
			if (queued > 0)
				svcSleepThread(2 * 1000 * 1000);
		}
	}
}

static void dspCallback(void *arg)
{
	(void)arg;
	LightEvent_Signal(&wake);
}

bool musicInit(void)
{
	if (R_FAILED(ndspInit()))
		return false;
	samples = linearAlloc(BUFFERS * FRAMES * 4);
	if (!samples) {
		ndspExit();
		return false;
	}
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	ndspChnReset(CHANNEL);
	ndspChnSetInterp(CHANNEL, NDSP_INTERP_POLYPHASE);
	ndspChnSetRate(CHANNEL, RATE);
	ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16);
	musicMute(muted);
	memset(waveBufs, 0, sizeof(waveBufs));
	for (int i = 0; i < BUFFERS; i++) {
		waveBufs[i].data_pcm16 = samples + i * FRAMES * 2;
		waveBufs[i].status = NDSP_WBUF_DONE;
	}
	LightEvent_Init(&wake, RESET_ONESHOT);
	LightLock_Init(&lock);
	quit = false;

	// just above the main thread, so the music doesn't wait for a slow frame,
	// and on a core of its own when there is one
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	bool isNew = false;
	APT_CheckNew3DS(&isNew);
	if (isNew)
		thread = threadCreate(decodeThread, NULL, 128 * 1024, prio - 1, 2, false);
	if (!thread && R_SUCCEEDED(APT_SetAppCpuTimeLimit(50)))
		thread = threadCreate(decodeThread, NULL, 128 * 1024, prio - 1, 1, false);
	if (!thread)
		thread = threadCreate(decodeThread, NULL, 128 * 1024, prio - 1, -1, false);
	if (!thread) {
		linearFree(samples);
		ndspExit();
		return false;
	}
	ndspSetCallback(dspCallback, NULL);
	ready = true;
	return true;
}

void musicExit(void)
{
	if (!ready)
		return;
	quit = true;
	LightEvent_Signal(&wake);
	threadJoin(thread, U64_MAX);
	threadFree(thread);
	ndspSetCallback(NULL, NULL);
	ndspChnWaveBufClear(CHANNEL);
	closeTrack();
	linearFree(samples);
	ndspExit();
	ready = false;
}

void musicStop(void)
{
	if (!ready)
		return;
	LightLock_Lock(&lock);
	ndspChnWaveBufClear(CHANNEL);
	for (int i = 0; i < BUFFERS; i++) {
		waveBufs[i].status = NDSP_WBUF_DONE;
		partFrames[i] = 0;
	}
	closeTrack();
	repeatPath[0] = 0;
	inIntro = false;
	req.on = false;
	stops++;
	LightLock_Unlock(&lock);
}

// the options' "Mute Music": the music goes on, silent
void musicMute(bool on)
{
	muted = on;
	if (!samples)
		return;
	float v = on ? 0.0f : volume;
	float mix[12] = { v, v };
	ndspChnSetMix(CHANNEL, mix);
}

// bgsong.setVolume(): 0 to 1
void musicVolume(float v)
{
	volume = v < 0 ? 0 : v > 1 ? 1 : v;
	musicMute(muted);
}

float musicGetVolume(void)
{
	return volume;
}

bool musicMuted(void)
{
	return muted;
}

void musicPlay(const char *intro, const char *repeat)
{
	musicPlayAt(intro, repeat, 0);
}

void musicPlayAt(const char *intro, const char *repeat, float seconds)
{
	if (!ready)
		return;
	if (!intro && !repeat)
		musicStop();
	else
		request(intro, repeat, seconds);
}

void musicSwitchLoop(const char *repeat)
{
	if (!ready)
		return;
	float seconds = 0;
	LightLock_Lock(&lock);
	if (vorbis) {
		int at = stb_vorbis_get_sample_offset(vorbis);
		unsigned rate = stb_vorbis_get_info(vorbis).sample_rate;
		if (at > 0 && rate)
			seconds = (float)at / rate;
	}
	LightLock_Unlock(&lock);
	request(NULL, repeat, seconds);
}

bool musicPlaying(void)
{
	if (!ready)
		return false;
	LightLock_Lock(&lock);
	// (one being opened counts: asked for again every frame, it would never start)
	bool on = vorbis != NULL || req.on || opening;
	for (int i = 0; i < BUFFERS; i++)
		if (waveBufs[i].status == NDSP_WBUF_QUEUED || waveBufs[i].status == NDSP_WBUF_PLAYING)
			on = true;
	LightLock_Unlock(&lock);
	return on;
}

