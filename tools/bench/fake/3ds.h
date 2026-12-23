#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64; typedef s32 Result;
enum { KEY_A=1, KEY_B=2, KEY_SELECT=4, KEY_START=8, KEY_DRIGHT=16, KEY_DLEFT=32, KEY_DUP=64, KEY_DDOWN=128,
 KEY_R=256, KEY_L=512, KEY_X=1024, KEY_Y=2048, KEY_RIGHT=16, KEY_LEFT=32, KEY_UP=64, KEY_DOWN=128,
 KEY_CPAD_RIGHT=1<<28, KEY_CPAD_LEFT=1<<29, KEY_CPAD_UP=1<<30, KEY_CPAD_DOWN=1u<<31, KEY_ZL=1<<14, KEY_ZR=1<<15, KEY_TOUCH=1<<20 };
typedef struct { u16 px, py; } touchPosition;
void hidTouchRead(touchPosition *);
typedef struct { s16 dx, dy; } circlePosition;
void hidCircleRead(circlePosition *);
enum { GFX_TOP, GFX_BOTTOM }; enum { GFX_LEFT };
enum { GPU_NEAREST = 0, GPU_LINEAR = 1 };
typedef struct C3D_RenderTarget C3D_RenderTarget;
enum { C3D_DEFAULT_CMDBUF_SIZE=1, C2D_DEFAULT_MAX_OBJECTS=1, C3D_FRAME_SYNCDRAW=1 };
void osSetSpeedupEnable(bool); u64 osGetTime(void); Result romfsInit(void); Result romfsExit(void);
void gfxInitDefault(void); void gfxExit(void); bool C3D_Init(size_t); void C3D_Fini(void);
bool C2D_Init(size_t); void C2D_Fini(void); void C2D_Prepare(void);
C3D_RenderTarget *C2D_CreateScreenTarget(int, int); void C2D_TargetClear(C3D_RenderTarget *, u32);
void C2D_SceneBegin(C3D_RenderTarget *); bool C3D_FrameBegin(u8); void C3D_FrameEnd(u8);
bool aptMainLoop(void); void hidScanInput(void); u32 hidKeysDown(void); u32 hidKeysHeld(void);
void C3D_TexSetFilter(void *, int, int);
// the network: the PC's own sockets
#include <time.h>
static inline Result socInit(u32 *b, u32 s) { return 0; }
static inline Result socExit(void) { return 0; }
#define R_FAILED(r) ((r) < 0)
#define U64_MAX UINT64_MAX
typedef void *Thread;
static inline Thread threadCreate(void (*f)(void *), void *a, size_t n, int p, int c, bool d) { return NULL; }
static inline Result threadJoin(Thread t, u64 n) { return 0; }
static inline void threadFree(Thread t) {}
static inline void aptSetSleepAllowed(bool b) {}
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
static inline void svcSleepThread(s64 ns) { usleep(ns / 1000); }
// as on the console, a port has to be named
static inline int consoleBind(int s, const struct sockaddr *a, socklen_t n) {
	if (!((const struct sockaddr_in *)a)->sin_port) { errno = EINVAL; return -1; }
	return bind(s, a, n);
}
#define bind consoleBind

static inline u64 svcGetSystemTick(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }

typedef struct { int x; } SwkbdState;
typedef enum { SWKBD_BUTTON_LEFT, SWKBD_BUTTON_MIDDLE, SWKBD_BUTTON_RIGHT, SWKBD_BUTTON_NONE } SwkbdButton;
enum { SWKBD_TYPE_NORMAL, SWKBD_TYPE_QWERTY, SWKBD_TYPE_NUMPAD, SWKBD_TYPE_WESTERN };
void swkbdInit(SwkbdState *, int, int, int); void swkbdSetHintText(SwkbdState *, const char *);
void swkbdSetInitialText(SwkbdState *, const char *); SwkbdButton swkbdInputText(SwkbdState *, char *, size_t);

static inline Result swkbdSetNumpadKeys(SwkbdState *k, int l, int r) { return 0; }
