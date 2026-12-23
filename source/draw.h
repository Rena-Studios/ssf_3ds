#ifndef DRAW_H
#define DRAW_H

#include <citro2d.h>
#include "fighter.h"

#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define BOT_H 240

#define COL(r, g, b, a) ((u32)(r) | (u32)(g) << 8 | (u32)(b) << 16 | (u32)(a) << 24)

// The original's camera. The stage moves around player 1 (matchView()) in the
// battle clip, and the battle clip moves a little on its page: panx, pany, its
// distance from where it's placed, in the page's pixels. No zoom: the
// 700 x 400 page is drawn at 0.6, centred: 17 px of it are cut on each side.
typedef struct {
	float panx, pany;
	int panspeedx, panspeedy;
	float x0, y0, scale, scaley; // stage to top screen
	float tagx[MAX_PLAYERS], tagy[MAX_PLAYERS]; // the names' _x, _y in the battle clip
	int who; // the player it follows (another console's: not in the original)
} Camera;

// The characters whose sprites are kept loaded (and the ones they become),
// from the next drawBeginFrame(); -1 is nobody.
void drawUseCharacters(const int *list, int n);
bool drawHasCharacter(int ch);
// The stage whose pictures are loaded, the same way (NULL: none).
void drawUseStage(const Stage *s);
// the enemies', the targets' and the hands' pictures, the same way
void drawUseLevel(bool enemies, bool targets, int hands);
void drawInit(void);
void drawExit(void);
// to call once per frame, before any text
void drawBeginFrame(void);

// text in the system font; flags: C2D_AlignCenter, C2D_AlignRight
void drawText(float x, float y, float size, u32 color, u32 flags, const char *fmt, ...)
	__attribute__((format(printf, 6, 7)));
// the same with a dark outline, for text over the stage
void drawTextOutlined(float x, float y, float size, u32 color, u32 flags, const char *fmt, ...)
	__attribute__((format(printf, 6, 7)));
void drawRect(float x, float y, float w, float h, u32 color);
void drawFrame(float x, float y, float w, float h, float t, u32 color);

void cameraInit(Camera *c, const Match *m, int who);
// one frame of the original (30 per second), once the fight has started
void cameraUpdate(Camera *c, const Match *m);

// the fight on the top screen: stage, players, blasts, damage meters
void drawMatch(const Match *m, const Camera *c, unsigned frame);
// the damage meters and the clock, over everything; set: whose places in hud.h
void drawMatchHud(const Match *m, int set);

// a character in a pose, posetime frames (30 a second) after it started, its
// feet at a screen position (also the select and results screens)
void drawCharacter(int ch, Pose pose, int posetime, bool onground, bool right, float sx, float sy,
	float scale, bool flash, int alpha);

// an interface picture (ui_gfx: portraits, stock icons, logo) at its top-left
// corner; grey 0..1 darkens it; false if the sheet is missing
bool drawUi(int image, float x, float y, float scale, float grey, int alpha);
// the middle of a character's picture in a pose, from its feet (to centre it)
float charCenter(int ch, Pose pose, int posetime);

extern const u32 player_colors[MAX_PLAYERS];
extern const u32 team_colors[3]; // the VS options'

#endif
