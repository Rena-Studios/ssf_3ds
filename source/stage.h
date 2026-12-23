#ifndef STAGE_H
#define STAGE_H

#include <stdbool.h>

// A box in Flash pixels (y goes down)
typedef struct { float x, y, w, h; } Box;

// a box by its corners, from a clip's origin
typedef struct { float x0, y0, x1, y1; } Rect;
// a picture in its sheet (-1: none), and its corner from where it's placed
typedef struct { short image, x, y; } ScreenPic;

static inline bool boxHit(Box a, Box b) {
	return a.x <= b.x + b.w && b.x <= a.x + a.w && a.y <= b.y + b.h && b.y <= a.y + a.h;
}

#define MAX_PLATFORMS 28 // (the targets' building; 5 on the VS stages)
#define MAX_GROUNDS 19  // (the first level of Adventure; 3 on the VS stages)
#define MAX_PLAYERS 4

// A picture: its atlas (Stage.sheets) and image, its top-left corner and scale
typedef struct { short sheet, image; float x, y, scalex, scaley; } StagePic;
// a name over a player ("Player 1"...), at its size on the top screen, from
// the name clip's origin
typedef struct { short sheet, image, x, y; } StageTag;

// A VS stage, in its battle clip's coordinates (tools/fla/export_stage.py).
// The first ground is "ground", an invisible platform (player 1's code runs on
// it as "this"): players stand on its bounds (hitTest), landing at its _y;
// deaths, respawns and walls are measured from its _x, _y and _width. "ground2"
// and "ground3" are stood on and block the same way. "platformN" are stood on
// from above and dropped through with down; "range" is where the CPU heads
// back to. The pictures keep their place from the ground all the time.
// pagex, pagey, pagescale: where the battle clip is on the original's 700 x 400
// page. The backdrop is in the page's own pixels, and doesn't move.
typedef struct {
	const char *name;
	const char *id; // the page's label
	const char *music; // startmusic.attachSound()
	float btnx, btny; // its button's place on the Level Select page
	float pagex, pagey, pagescale, pagescaley;
	float x, y;   // ground._x, ground._y
	Box grounds[MAX_GROUNDS];
	int ground_count;
	Box platforms[MAX_PLATFORMS];
	int platform_count;
	float rangex, rangew; // range._x, range._width
	float leftbounds, rightbounds, topbounds, bottombounds;
	float startx[MAX_PLAYERS], starty[MAX_PLAYERS]; // the players' clips' _x, _y at the start
	const char *const *sheets;
	int sheet_count;
	const StagePic *pics; // from the bottom up
	int pic_count;
	const StagePic *back;
	int back_count;
	StageTag tags[MAX_PLAYERS];
	bool tagsover; // the names are over the players
} Stage;

enum { STAGE_GREENHILLS, STAGE_FD, STAGE_HYRULE, STAGE_PEACH, STAGE_BATTLEFIELD, STAGE_SUBCON, STAGE_STADIUM, STAGE_WHISPY, STAGE_COUNT };
extern const Stage stages[STAGE_COUNT];

#endif
