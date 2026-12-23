#ifndef HUD_H
#define HUD_H

#include "stage.h"

// The damage meters of a VS battle (tools/fla/export_hud.py), in top screen
// pixels: the original's 700 x 400 screen at 0.6, centred.

// a character of a text field's font: its picture in hud_sheet_path (-1: none),
// where that starts from the pen on the baseline, and the pen's advance; its
// shadow is the next picture, shadowx, shadowy from it
typedef struct { short image; float x, y, adv; short shadowx, shadowy; } HudGlyph;
typedef struct { const HudGlyph *glyphs; int ascent; } HudFont; // glyphs in hud_chars order

// a text field: the top-left corner and width inside its margins, its font,
// its alignment (0 left, 1 right, 2 centre) and colour (RGBA, citro2d order)
typedef struct { float x, y, w; int font, align; unsigned color; } HudField;

// a player's meter: "health" (health + "%"), "lives" ("x " + lives), and where
// the character's stock icon clip (<id>life) is attached, at scale
typedef struct { HudField health, lives; float headx, heady, scale; } HudPlayer;

extern const HudFont hud_fonts[];
extern const char hud_chars[];
// the shadow of a stock icon, by its picture in ui_gfx (image -1: not a stock
// icon), from the icon's top-left corner
typedef struct { short image, x, y; } HudShadow;
extern const HudShadow hud_lifeshadows[];

// Clock_mc
typedef struct { HudField minutes, colon, seconds, hundredths; } HudClock;

// by stage (stages[], then the single player modes'), and player
enum { HUD_MULTIMAN = STAGE_COUNT, HUD_LEVEL, HUD_TARGETS, HUD_WAITING, HUD_COUNT };
extern const HudPlayer hud_players[HUD_COUNT][MAX_PLAYERS];
extern const HudClock hud_clocks[HUD_COUNT];
extern const char hud_sheet_path[];

#endif
