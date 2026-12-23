// Fake 3DS for the PC: keys from a script (one line = one 60 Hz frame:
// letters for the held keys, "SHOT name" to dump that frame's draw calls),
// draw calls written to shots/<name>.txt for render.py.
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "sfx.h"
static u32 held, prev; static touchPosition touched; static circlePosition circle; static char shot[64]; static FILE *out; static int scr;
// the repository (gfx/): REPO from build.sh, or $PROJ
static const char *proj(void) { const char *p = getenv("PROJ"); return p ? p : REPO; }
struct FakeSheet { char path[4096][256]; Tex3DS_SubTexture sub[4096]; int count; };
static C3D_Tex tex = {1024, 1024};
// REALTIME=1: 60 frames a second and a clock that goes on, for a match between
// two of these programs
#include <time.h>
#include <unistd.h>
static bool realtime(void) { static int r = -1; if (r < 0) r = getenv("REALTIME") != NULL; return r; }
static u64 clockms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ull + t.tv_nsec / 1000000; }
u64 osGetTime(void) { return realtime() ? clockms() : 12345; }
void osSetSpeedupEnable(bool b) {} Result romfsInit(void) { return 0; } Result romfsExit(void) { return 0; }
void gfxInitDefault(void) {} void gfxExit(void) {} bool C3D_Init(size_t a) { return true; } void C3D_Fini(void) {}
bool C2D_Init(size_t a) { return true; } void C2D_Fini(void) {} void C2D_Prepare(void) {}
void C3D_TexSetFilter(void *t, int a, int b) {}
C3D_RenderTarget *C2D_CreateScreenTarget(int s, int b) { return (C3D_RenderTarget *)(intptr_t)(s + 1); }
void C2D_TargetClear(C3D_RenderTarget *t, u32 c) { scr = (int)(intptr_t)t - 1; if (out) fprintf(out, "clear %d %u\n", scr, c); }
void C2D_SceneBegin(C3D_RenderTarget *t) { scr = (int)(intptr_t)t - 1; }
bool C3D_FrameBegin(u8 f) { if (*shot) { char p[128]; snprintf(p, sizeof p, "shots/%s.txt", shot); out = fopen(p, "w"); } return true; }
void C3D_FrameEnd(u8 f) { if (out) { fclose(out); out = NULL; fprintf(stderr, "shot %s\n", shot); } *shot = 0; }
// 'W' and 'Q': a single player mode's fight is won, lost
#include "fighter.h"
static int ending, endingtime;
void __real_matchStep(Match *m);
void __wrap_matchStep(Match *m) {
	__real_matchStep(m);
	if (ending == 1) m->won = true;
	if (ending == 2) { m->lost = true; m->f[0].lives = 0; }
	ending = 0;
}
bool aptMainLoop(void) {
	char line[256];
	if (realtime()) { static u64 n; static u64 t0; if (!n++) t0 = clockms(); s64 left = t0 + n * 50 / 3 - clockms(); if (left > 0) usleep(left * 1000); }
	if (!fgets(line, sizeof line, stdin)) return false;
	prev = held; held = 0;
	if (endingtime && !--endingtime) ending = 0; // it isn't for the next fight
	if (!strncmp(line, "SHOT ", 5)) { sscanf(line + 5, "%63s", shot); held = prev; return true; }
	// "T x y": the touch screen, "C dx dy": the Circle Pad (up is positive)
	circle.dx = circle.dy = 0;
	int x, y;
	if (sscanf(line, "T %d %d", &x, &y) == 2) { held = KEY_TOUCH; touched.px = x; touched.py = y; return true; }
	if (sscanf(line, "C %d %d", &x, &y) == 2) { circle.dx = x; circle.dy = y; return true; }
	for (char *c = line; *c; c++) switch (*c) {
		case 'a': held |= KEY_A; break; case 'b': held |= KEY_B; break; case 's': held |= KEY_START; break;
		case 'e': held |= KEY_SELECT; break; case 'l': held |= KEY_LEFT; break; case 'r': held |= KEY_RIGHT; break;
		case 'u': held |= KEY_UP; break; case 'd': held |= KEY_DOWN; break; case 'L': held |= KEY_L; break;
		case 'R': held |= KEY_R; break; case 'x': held |= KEY_X; break; case 'y': held |= KEY_Y; break;
		case 'W': ending = 1; endingtime = 3; break; case 'Q': ending = 2; endingtime = 3; break;
	}
	return true;
}
void hidScanInput(void) {} void hidTouchRead(touchPosition *t) { *t = touched; } void hidCircleRead(circlePosition *c) { *c = circle; } u32 hidKeysHeld(void) { return held; } u32 hidKeysDown(void) { return held & ~prev; }
// a sheet: its gfx/<name>.t3s, one png per line
C2D_SpriteSheet C2D_SpriteSheetLoad(const char *path) {
	const char *n = strstr(path, "gfx/"); if (!n) return NULL; n += 4;
	char name[96]; snprintf(name, sizeof name, "%s", n); char *dot = strrchr(name, '.'); if (dot) *dot = 0;
	char t3s[256]; snprintf(t3s, sizeof t3s, "%s/gfx/%s.t3s", proj(), name);
	FILE *f = fopen(t3s, "r"); if (!f) { fprintf(stderr, "no sheet %s\n", path); return NULL; }
	struct FakeSheet *s = calloc(1, sizeof *s); char line[256];
	if (!fgets(line, sizeof line, f)) line[0] = 0;
	while (fgets(line, sizeof line, f) && s->count < 4096) {
		line[strcspn(line, "\r\n")] = 0; if (!*line) continue;
		snprintf(s->path[s->count], sizeof s->path[0], "%s", line);
		// the png's real size (its IHDR), as the subtexture's
		char png[600]; snprintf(png, sizeof png, "%s/gfx/%s", proj(), line); FILE *pf = fopen(png, "rb"); unsigned char hd[24] = {0};
		if (pf) { if (fread(hd, 1, 24, pf) != 24) memset(hd, 0, 24); fclose(pf); }
		s->sub[s->count].width = hd[16] << 24 | hd[17] << 16 | hd[18] << 8 | hd[19];
		s->sub[s->count].height = hd[20] << 24 | hd[21] << 16 | hd[22] << 8 | hd[23]; s->count++;
	}
	fclose(f); return s;
}
void C2D_SpriteSheetFree(C2D_SpriteSheet s) { free(s); }
size_t C2D_SpriteSheetCount(C2D_SpriteSheet s) { return s ? s->count : 0; }
static struct FakeSheet *lastsheet; static int lastidx;
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet s, size_t i) {
	if (!s || (int)i >= s->count) { fprintf(stderr, "ERROR sheet index %zu\n", i); abort(); }
	lastsheet = s; lastidx = i; C2D_Image im = { &tex, &s->sub[i] }; return im;
}
bool C2D_DrawImageAt(C2D_Image i, float x, float y, float d, const C2D_ImageTint *t, float sx, float sy) {
	if (out && lastsheet && i.subtex == &lastsheet->sub[lastidx])
		{
		fprintf(out, "%s %d %g %g %g %g %u %s\n", t && t->corners[0].blend > .99f ? "mask" : "img", scr, sx < 0 ? x + i.subtex->width * -sx : x, y, sx, sy, t ? t->corners[0].color : 0xFFFFFFFFu, lastsheet->path[lastidx]);
		if (t && t->corners[0].blend > 0 && t->corners[0].blend <= .99f) // partly in a colour: its shape over it
			fprintf(out, "mask %d %g %g %g %g %u %s\n", scr, sx < 0 ? x + i.subtex->width * -sx : x, y, sx, sy,
				(t->corners[0].color & 0xffffff) | (u32)((t->corners[0].color >> 24) * t->corners[0].blend) << 24, lastsheet->path[lastidx]);
		}
	return true;
}
bool C2D_DrawImageAtRotated(C2D_Image i, float x, float y, float d, float a, const C2D_ImageTint *t, float sx, float sy) {
	if (out && lastsheet && i.subtex == &lastsheet->sub[lastidx])
		fprintf(out, "rot %d %g %g %g %g %g %s\n", scr, x, y, a, sx, sy, lastsheet->path[lastidx]);
	return true;
}
void C2D_PlainImageTint(C2D_ImageTint *t, u32 c, float b) { for (int k = 0; k < 4; k++) { t->corners[k].color = c; t->corners[k].blend = b; } }
C2D_TextBuf C2D_TextBufNew(size_t n) { return (void *)1; } void C2D_TextBufDelete(C2D_TextBuf b) {} void C2D_TextBufClear(C2D_TextBuf b) {}
const char *C2D_TextParse(C2D_Text *t, C2D_TextBuf b, const char *s) { snprintf(t->s, 256, "%s", s); return s + strlen(s); }
void C2D_TextOptimize(const C2D_Text *t) {}
void C2D_DrawText(const C2D_Text *t, u32 flags, float x, float y, float z, float sx, float sy, ...) {
	if (!out) return;
	va_list a; va_start(a, sy); u32 c = flags & C2D_WithColor ? va_arg(a, u32) : 0xFF000000; va_end(a);
	fprintf(out, "text %d %g %g %g %u %u %s\n", scr, x, y, sx, c, flags, t->s); }
bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c) { if (out) fprintf(out, "rect %d %g %g %g %g %u\n", scr, x, y, w, h, c); return true; }
bool C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 a, u32 b, u32 c, u32 d) { if (out) fprintf(out, "grad %d %g %g %g %g %u %u %u %u\n", scr, x, y, w, h, a, b, c, d); return true; }
bool C2D_DrawCircleSolid(float x, float y, float z, float r, u32 c) { if (out) fprintf(out, "circle %d %g %g %g %u\n", scr, x, y, r, c); return true; }
bool C2D_DrawTriangle(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float x2, float y2, u32 c2, float z) { if (out) fprintf(out, "tri %d %g %g %g %g %g %g %u\n", scr, x0, y0, x1, y1, x2, y2, c0); return true; }
bool C2D_DrawLine(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float t, float z) { if (out) fprintf(out, "line %d %g %g %g %g %g %u\n", scr, x0, y0, x1, y1, t, c0); return true; }
bool sfxInit(void) { return true; } void sfxExit(void) {}
void sfxPlay(Sfx s) { if (getenv("SFXLOG")) fprintf(stderr, "sfx %d\n", (int)s); }
void sfxLoadBank(int b, const char *n, const char *const e[2]) {}
void sfxPlayBank(int b, int n) { if (getenv("SFXLOG")) fprintf(stderr, "sfx bank %d %d\n", b, n); }
int sfxPlaySelect(const char *n) { if (getenv("SFXLOG")) fprintf(stderr, "sfx select %s\n", n); return 40; }
int sfxLength(Sfx s) { return 60; }
#include "music.h"
#define ML(...) do { if (getenv("MUSICLOG")) fprintf(stderr, __VA_ARGS__); } while (0)
static bool mplay;
bool musicInit(void) { return true; } void musicExit(void) {}
void musicPlay(const char *a, const char *b) { mplay = true; ML("music play %s %s\n", a ? a : "-", b ? b : "-"); }
void musicPlayAt(const char *a, const char *b, float s) { musicPlay(a, b); }
void musicSwitchLoop(const char *r) {} void musicStop(void) { mplay = false; ML("music stop\n"); }
static float mvol = 1; void musicVolume(float v) { mvol = v; ML("music volume %.2f\n", v); } float musicGetVolume(void) { return mvol; }
bool musicPlaying(void) { return mplay; } void musicMute(bool on) {} bool musicMuted(void) { return false; }
// the keyboard: always "Tester"
void swkbdInit(SwkbdState *k, int t, int n, int m) {} void swkbdSetHintText(SwkbdState *k, const char *s) {} void swkbdSetInitialText(SwkbdState *k, const char *s) {}
SwkbdButton swkbdInputText(SwkbdState *k, char *b, size_t n) {
	// what's typed: TYPED="one,two", then "Tester"
	static const char *t; static bool first = true;
	if (first) { t = getenv("TYPED"); first = false; }
	if (!t || !*t) { snprintf(b, n, "Tester"); return SWKBD_BUTTON_RIGHT; }
	int l = strcspn(t, ","); snprintf(b, n, "%.*s", l, t); t += l; if (*t) t++;
	return SWKBD_BUTTON_RIGHT;
}
