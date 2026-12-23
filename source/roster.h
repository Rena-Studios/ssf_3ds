#ifndef ROSTER_H
#define ROSTER_H

#include <citro2d.h>
#include <stdbool.h>

// The bottom screen's art (the port's own): the characters' sprites enlarged, and
// panels drawn after the original's menus.

typedef struct { short image, w, h; } RosterPic;
typedef struct { const char *id; RosterPic pics[2]; } RosterEntry; // standing, and in a move
extern const RosterEntry roster_gfx[];
extern const int roster_gfx_count;

void rosterInit(void);
void rosterExit(void);
// the largest scale, by quarters up to most, at which a character fits in w x h
float rosterScale(int ch, bool move, float w, float h, int most);
// a character, the middle of its picture at x and its bottom at y
void rosterDraw(int ch, bool move, float x, float y, float scale, bool right, float alpha);
// its shape alone, in a colour
void rosterShape(int ch, bool move, float x, float y, float scale, bool right, u32 color);
// the select's hand, the tip of its finger at x, y
void handDraw(float x, float y, u32 color);

// the game's own fonts (screen_gfx.c), all of LilyUPC
enum { FONT_SMALL = 0, FONT_BODY = 3, FONT_TITLE = 11, FONT_BIG = 10 };
// a text in one of them, '\n' for another line; align: 0 left, 1 right, 2 centred on x
void label(int font, float x, float y, int align, u32 color, const char *fmt, ...)
	__attribute__((format(printf, 6, 7)));

// the menus' page: the grid, then (over the art) the frame, with its title and,
// on the right, its keys
#define GRID_COLOR 0xff341b34
void panelGrid(void);
void panelFrame(u32 color, const char *title, const char *keys);
// a black box with a white edge, as the menus' description
void panelBox(float x, float y, float w, float h);
// a button to touch
void panelButton(float x, float y, float w, float h, u32 color, const char *text);

#endif
