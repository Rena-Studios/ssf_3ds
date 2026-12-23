#ifndef LEVEL_H
#define LEVEL_H

#include "level_ids.h"
#include "stage.h"

// What only the single player modes have (tools/fla/export_levels.py): their
// levels, the enemies, the targets, the two hands. Places are in the battle
// clip's coordinates, as in stage.h.

typedef struct { short kind; float x, y; } EnemySpot; // where its clip is placed

typedef enum { GOAL_NONE, GOAL_TOUCH, GOAL_FEET, GOAL_DOOR } Goal; // touched, stood on, All-Star's way out

typedef struct {
	Stage stage;
	float playerscale; // player 1's clip
	const EnemySpot *enemies;
	int enemy_count;
	Goal goal;
	Box goalbox;
	bool has_life; // the place where 5 seconds give a life
	Box lifebox;
	bool pushes; // the targets' walls send player 1 back in: ground.speed = 5, -5
	float pushleft, pushright;
} Level;
extern const Level levels[LEVEL_COUNT];

// a frame of an enemy: its picture in level_enemies.t3x (-1: none), where it
// starts from the clip's origin on the screen, and its "stance"'s bounds
typedef struct { short image, x, y; Rect box; } EnemyFrame;
typedef struct {
	const char *name;
	int xspeed, yspeed;
	bool ground; // enemytype: "ground" or "air"
	int damage, sight;
	int always;  // out of its sight: 0 nothing, 1 it can be hit, 2 it falls too
	bool has_stance; // (one has none: its script can't move it or have it hit)
	bool flipped;    // its stance starts mirrored
	float originx, originy; // its stance's origin, that turning mirrors around
	Rect attack, whole;
	const EnemyFrame *stance; // from its stance's origin, turned right
	int stance_count;
	const EnemyFrame *dead;   // from its clip's origin
	int dead_count;
} EnemyKind;
extern const EnemyKind enemy_kinds[ENEMY_COUNT];

// a target's middle, a frame at a time (one point: it doesn't move)
typedef struct { float x, y; } TargetPoint;
typedef struct { const TargetPoint *points; int count; } TargetPath;
#define TARGETS 8
typedef struct { const char *id; TargetPath targets[TARGETS]; } TargetSet;
extern const TargetSet target_sets[TARGET_SETS]; // by character
extern const ScreenPic target_pics[TARGET_FRAMES]; // in level_targetart.t3x: whole, then breaking
extern const Rect target_box;

// A frame of Master Hand's clip or Crazy Hand's: its pictures (more than one
// when the clip stops there and one inside plays on), in its sheet, from its
// origin and to be scaled (the hand, and its shots;
// image: 1000 times its sheet, plus its picture there); its bounds, its stance's and its attack box's
typedef struct { short first, count; Rect whole; bool has_stance; Rect stance; bool has_attack; Rect attack; } HandFrame;
typedef struct { float x, y, scale; const char *sheets[2]; const ScreenPic (*images)[2]; const HandFrame *frames; } HandGfx;
extern const HandGfx hand_gfx[2];
#define HAND_FRAMES 187

#endif
