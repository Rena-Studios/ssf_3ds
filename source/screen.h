#ifndef SCREEN_H
#define SCREEN_H

#include <citro2d.h>
#include <stdbool.h>
#include "screen_ids.h"
#include "stage.h"

// The original's menus and what a fight shows over the stage, in top screen
// pixels (tools/fla/export_screens.py): its page at 0.6, centred.

// a place, turned (radians) and scaled
typedef struct { float x, y, turn, scale; } ButtonMove;
typedef struct { ScreenPic up, over; float x, y; } MenuButton;

typedef struct { short image, x, y; float adv; } FontGlyph;
typedef struct { const FontGlyph *glyphs; float ascent; } Font; // from ' ' to '~'

// a text field: the variable it shows, its place inside the margins, font,
// alignment (0 left, 1 right, 2 centre), line height and colour
typedef struct { const char *var; float x, y, w, h; short font, align; float line; u32 color; } TextField;

// a menu: its background, its buttons (0: back), its fields, and its buttons
// all together (-1: none), falling away over 6 frames
#define FALL_FRAMES 6
typedef struct { short bg; const MenuButton *buttons; int button_count; const TextField *fields; int field_count; ScreenPic fall; ButtonMove falls[FALL_FRAMES]; } Menu;
// the other pages; cards: each player's card, and the picture on it
typedef struct { short bg; const TextField *fields; int field_count; struct { float x, y, px, py; } cards[4]; } Page;
// a character on the grid
typedef struct { const char *id; float x, y; ScreenPic pic, card; } Tile;
typedef struct { unsigned back; struct { float x, y, alpha; } texts[3]; } IntroFrame;

// a page of a single player mode: who stands on it (the player, 1 to 4, its clip's
// origin and scale, negative: mirrored)
typedef struct { short bg; const TextField *fields; int field_count; struct { short who; float x, y, scale; } actors[10]; int actor_count; } SoloPage;
// what a mode shows over the fight; spots: Training's switches, All-Star's next fighters
typedef struct { ScreenPic pic; const TextField *fields; int field_count; struct { float x, y; } spots[3]; } Overlay;
typedef struct { ScreenPic pic; float x, y; } PlacedPic;

extern const SoloPage solo_pages[SOLO_COUNT];
extern const Overlay overlays[OVER_COUNT];
extern const PlacedPic solo_pics[SPIC_COUNT]; // (gameover: with the menus' pictures, the others with the fight's)
extern const MenuButton continue_buttons[2];
// How to Play's pages, arrows (left, right) and opening: romfs:/gfx/howto.t3x
extern const ScreenPic howto_pages[HOWTO_PAGES], howto_arrows[2], howto_ready;
extern const ScreenPic credits_pics[CREDITS_PICS]; // romfs:/gfx/credits.t3x
extern const float credits_x, credits_y, credits_end;
extern const Menu menus[MENU_COUNT];
extern const Page pages[PAGE_COUNT];
extern const Tile tiles[TILE_COUNT];
extern const ScreenPic menu_pics[PIC_COUNT];
extern const float title_begin[2], option_switches[3][2];
extern const ScreenPic intro_pics[3];
extern const IntroFrame intro[INTRO_FRAMES];
// the "+1" and "-1" of a match without lives: x and y in the meter's clip, from the
// stock icon's place, and how much of it shows
#define SCORE_FRAMES 32
typedef struct { float x, y, alpha; } ScoreFrame;
extern const ScreenPic score_pics[2];
extern const ScoreFrame score_frames[2 * SCORE_FRAMES];
extern const ScreenPic ready_pics[56], pause_pic, blow_pics[BLOW_FRAMES];
extern const float ready_at[2], blow_at[2];
extern const unsigned pause_dim;
extern const short blow_labels[5]; // "left", "right", "top", "bottom", the end
extern const Font fonts[];
extern const char *const backgrounds[];

#define PAGE_COLOR 0xff341b34 // the page behind everything

void screenInit(void);
void screenExit(void);
// the background and the sheets to have (from the next screenBeginFrame());
// bg: an index in backgrounds, or -1
void screenUse(int bg, bool menus, bool fight);
void screenUseCredits(bool on);
void screenUseHowto(bool on);
void screenBeginFrame(void);

void screenBackground(void);
void screenPic(const ScreenPic *p, float x, float y, float alpha);
void screenPicIn(const ScreenPic *p, float x, float y, u32 color, float blend); // tinted
void screenFightPic(const ScreenPic *p, float x, float y, float scale, float alpha);
void screenHowto(const ScreenPic *pic);
// the credits, a frame (30 a second) after they start
void screenCredits(float t);
void screenButton(const MenuButton *b, bool over);
void screenTurned(const ScreenPic *p, const ButtonMove *m);
// a text in a field; '\n' for another line; first: the lines skipped. Returns
// how many lines there are.
int screenText(const TextField *f, const char *text, int first);
int screenTextColor(const TextField *f, const char *text, int first, u32 color);
// the field showing a variable
const TextField *screenField(const TextField *f, int count, const char *var);

#endif
