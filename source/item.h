#ifndef ITEM_H
#define ITEM_H

#include "fighter.h"
#include "fighter_gfx.h"

// what a clip inside an item shows on a frame: its picture in items.t3x (-1:
// none) and where it starts from the clip's origin, its bounds
typedef struct { short image, x, y; Rect box; } ItemClipFrame;
typedef struct { const ItemClipFrame *frames; int count; } ItemClip;

// A frame of an item's clip: its drawing (item_clips, -1: none), its
// "attackbox" when that's a clip, and when it's the invisible box.
typedef struct {
	short pic; float px, py;
	short atk; float ax, ay;
	bool has_box; Rect box;
} ItemFrame;

// labels: "normal", "up", "down" (-1: none), "inactive"
typedef struct { const ItemFrame *frames; int count; int labels[3]; int inactive; } ItemDef;

// "item1" to "item10"
enum { ITEM_SHELL, ITEM_BOMB, ITEM_HEART, ITEM_TOMATO, ITEM_MINE, ITEM_SABER, ITEM_BAT, ITEM_FAN, ITEM_FLIPPER, ITEM_FLOWER, ITEM_COUNT };
enum { LABEL_NORMAL, LABEL_UP, LABEL_DOWN };

extern const ItemDef item_defs[ITEM_COUNT];
extern const ItemClip item_clips[];

// itemWait(): one may appear every 7 seconds
void itemsAppear(Match *m);
// a new one there (on the stage), in the next slot
void itemCreate(Match *m, int kind, float x, float y);
// the items' own scripts, after the players'
void itemsStep(Match *m);
// checkItem(): picking up, holding and using
void itemsCheck(Match *m, Fighter *f);
// checkhit()'s last loop
void itemsHit(Match *m, Fighter *f);
// a player out of the blast lines loses what it holds
void itemsDrop(Match *m, Fighter *f);
// the item follows a turn
void itemsTurn(Match *m, Fighter *f);
Box itemBounds(const Item *it);
bool itemAttackBox(const Item *it, Box *b);
// where to draw each of its two clips: false when there's nothing
bool itemPicture(const Item *it, int which, int *image, float *x, float *y);

#endif
