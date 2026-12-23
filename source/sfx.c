#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"

#define RATE 22050
#define FIRST 1 // channel 0 is the music's
#define CHANNELS 7

static const char *const names[SFX_COUNT] = {
	[SFX_PUNCH1] = "punch1", [SFX_PUNCH2] = "punch2", [SFX_PUNCH3] = "punch3",
	[SFX_PUNCH4] = "punch4", [SFX_PUNCH5] = "punch5",
	[SFX_CROWD] = "crowd_risky", [SFX_P1DEFEAT] = "p1defeated", [SFX_CPUDEFEAT] = "compdefeat",
	[SFX_READY] = "narrator_ready", [SFX_GO] = "narrator_go", [SFX_GAME] = "narrator_game",
	[SFX_SELECTMENU] = "selectmenu", [SFX_HIGHLIGHT] = "highlightmenu", [SFX_BACK] = "backmenu",
	[SFX_DEATH] = "death", [SFX_PAUSE] = "pausegame", [SFX_BEEP] = "timebeep",
	[SFX_WINNERIS] = "winneris", [SFX_TEAM1] = "team1", [SFX_TEAM2] = "team2",
	[SFX_NOCONTEST] = "nocontest", [SFX_CHEER] = "crowd_cheer", [SFX_BOO] = "crowd_boo", [SFX_CHOOSE] = "Narrator_choosecharacter",
	[SFX_ITEMAPPEAR] = "itemappear", [SFX_ITEMPICKUP] = "itempickup", [SFX_ITEMTHROW] = "itemthrow", [SFX_ITEMTOSS] = "itemtoss",
	[SFX_BOMBEXPLODE] = "bombexplode", [SFX_BOMBCLICK] = "bombclick", [SFX_SABER] = "zero3", [SFX_BATHIT] = "bathit", [SFX_FANHIT] = "fanhit",
	[SFX_FLIPPER] = "flipper", [SFX_FIREBURN] = "fireburn", [SFX_HEALTHGAIN] = "healthgain",
	[SFX_VERSUS] = "Narrator_versus", [SFX_MELEE] = "Narrator_melee", [SFX_CONTINUE] = "Narrator_continue", [SFX_GAMEOVER] = "Narrator_gameover",
	[SFX_CONGRATS] = "Narrator_congrats", [SFX_ALLSTAR] = "Narrator_allstar", [SFX_TRAINING] = "Narrator_training", [SFX_HOWTO] = "Narrator_howtoplay",
	[SFX_MASTERLAUGH] = "masterlaugh", [SFX_CRAZYLAUGH] = "crazylaugh", [SFX_MASTERSHOOT] = "mastershoot", [SFX_MASTERCRUSH] = "mastercrush",
	[SFX_MASTERPOKE] = "masterpoke", [SFX_MASTERDEAD] = "masterdead", [SFX_RACE] = "racefinish", [SFX_TARGETHIT] = "targethit",
	[SFX_FAILURE] = "failure", [SFX_COMPLETE] = "complete", [SFX_NEWRECORD] = "newrecord", [SFX_LIFEGET] = "lifeget", [SFX_SHELLHIT] = "shellhit",
};

// the fixed sounds, the banks, then the narrator's character name
#define BANK(b, n) (SFX_COUNT + (b) * 9 + (n) - 1)
#define SELECT (SFX_COUNT + SFX_BANKS * 9)
#define SLOTS (SELECT + 1)
static s16 *data[SLOTS];
static u32 samples[SLOTS];
static ndspWaveBuf bufs[CHANNELS];
static int next;
static bool on;

// a slot's sound, once no channel plays it
static void unload(int s) {
	if (!data[s]) return;
	for (int c = 0; c < CHANNELS; c++)
		if (bufs[c].data_vaddr == data[s]) {
			ndspChnWaveBufClear(FIRST + c);
			bufs[c].data_vaddr = NULL;
		}
	linearFree(data[s]);
	data[s] = NULL;
}

static void load(int s, const char *name) {
	char path[64];
	snprintf(path, sizeof path, "romfs:/sfx/%s.pcm", name);
	FILE *f = fopen(path, "rb");
	if (!f) return;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	data[s] = linearAlloc(size);
	if (data[s] && fread(data[s], 1, size, f) == (size_t)size) {
		samples[s] = size / 2;
		DSP_FlushDataCache(data[s], size);
	} else if (data[s]) {
		linearFree(data[s]);
		data[s] = NULL;
	}
	fclose(f);
}

bool sfxInit(void) {
	if (R_FAILED(ndspInit())) return false;
	on = true;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	for (int c = FIRST; c < FIRST + CHANNELS; c++) {
		ndspChnReset(c);
		ndspChnSetInterp(c, NDSP_INTERP_LINEAR);
		ndspChnSetRate(c, RATE);
		ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16);
		float mix[12] = {1, 1};
		ndspChnSetMix(c, mix);
	}
	for (int s = 0; s < SFX_COUNT; s++) load(s, names[s]);
	return true;
}

void sfxExit(void) {
	if (!on) return;
	ndspExit();
	for (int s = 0; s < SLOTS; s++) if (data[s]) linearFree(data[s]);
	on = false;
}

static void play(int s) {
	if (!on || !data[s]) return;
	int c = next;
	next = (next + 1) % CHANNELS;
	ndspChnWaveBufClear(FIRST + c);
	memset(&bufs[c], 0, sizeof bufs[c]);
	bufs[c].data_vaddr = data[s];
	bufs[c].nsamples = samples[s];
	ndspChnWaveBufAdd(FIRST + c, &bufs[c]);
}

void sfxPlay(Sfx s) { play(s); }

static int length(int s) { return on && data[s] ? (int)(samples[s] * 60 / RATE) : 0; }
int sfxLength(Sfx s) { return length(s); }

void sfxLoadBank(int bank, const char *name, const char *const extra[2]) {
	if (!on) return;
	for (int n = 1; n <= 9; n++) {
		unload(BANK(bank, n));
		if (!name || (n > 7 && !extra[n - 8])) continue;
		char s[32];
		if (n > 7) snprintf(s, sizeof s, "%s", extra[n - 8]);
		else snprintf(s, sizeof s, "%s%d", name, n);
		load(BANK(bank, n), s);
	}
}

void sfxPlayBank(int bank, int n) { play(BANK(bank, n)); }

int sfxPlaySelect(const char *name) {
	if (!on) return 0;
	char s[32];
	snprintf(s, sizeof s, "select_%s", name);
	unload(SELECT);
	load(SELECT, s);
	play(SELECT);
	return length(SELECT);
}
