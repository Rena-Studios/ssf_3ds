#ifndef FIGHTER_GFX_H
#define FIGHTER_GFX_H

#define MAX_CHAR_SHEETS 4

#include "chars.h"
#include "fighter.h"

// The characters' animations, from the original's FLA (tools/fla/export_fighters.py).
// One image per drawn frame, facing right, at 1:1 Flash pixels; x and y are
// its top-left corner relative to the feet.

// sheet: which of the character's atlases; index: the image in it
typedef struct { float x, y; short w, h; unsigned char sheet, index; } SpriteImage;
// frames at 30 per second; image -1: nothing; body: the clip's bounds then (in CharGfx.bodies)
typedef struct { short image, frames, body; } AnimFrame;

typedef enum {
	ANIM_LOOP,        // the clip loops
	ANIM_STOP,        // stop() on its last frame: it stays there
	ANIM_FALL,        // _parent.gotoAndPlay("falling") at its end
	ANIM_FALL_IN_AIR, // the same, only in the air (else it stops)
} AnimEnd;

enum {
	LOAD_NONE,
	LOAD_SPEED, // speed = value, by the facing
	LOAD_JUMP,  // jump = value (down)
	LOAD_FADE,  // _alpha = value, fading = true
};

typedef struct {
	const AnimFrame *frames;
	int count;
	AnimEnd end;
	Rect feet;        // the "feet" detection box on this label
	bool has_attack;  // an "attackbox" on this label (there for the whole pose)
	Rect attack;
	unsigned char load; // its clip's onClipEvent(load): LOAD_...
	short value;
} Anim;

// A frame script of a pose's clip attaching a projectile (attachMovie): when
// the pose's clip reaches that frame. From the player clip's _x, _y, _width
// and _height: x += _width * wx + cx, y += _height * hy + cy; facing left,
// mirrored or not, x -= _width * lw + lc.
typedef struct { Pose pose; short frame, shot; float wx, cx, hy, cy; bool mirror; float lw, lc; } ShotSpawn;

// a sound on a frame of a pose's clip: number 8 or 9 of the character's bank
typedef struct { Pose pose; short frame, sound; } PoseSound;

typedef struct CharGfx {
	const char *id;    // the clip's name without _MC ("mario")
	const char *const *sheets; // its atlases (romfs:/gfx/<id>.t3x, <id>_2.t3x...)
	int sheet_count;
	const SpriteImage *images;
	const Rect *bodies; // the character clip's bounds, as hitTest() sees them
	const ShotSpawn *spawns; // its projectiles
	int spawn_count;
	float originx, originy; // the clip's origin (the player clip's _x, _y), from the feet
	short pic, life;   // its portrait and stock icon in ui_gfx (-1: none)
	short lifex, lifey; // where the stock icon's picture starts in its clip (<id>life)
	bool bounce;       // its attackdown's box sends it back up (Link)
	const PoseSound *sounds;
	int sound_count;
	const char *extra[2]; // the files of sounds 8 and 9 (NULL: none)
	Anim poses[POSE_HURT + 1]; // in Pose order
} CharGfx;

// a place on the character select, as in the original's VS Mode page
// (Flash pixels, top-left corner of the portrait; locked: not unlocked at the start)
typedef struct { const char *id; float x, y, scale; bool locked; } SelectSlot;
extern const SelectSlot select_slots[];
extern const int select_slot_count;

// the interface pictures: portraits, stock icons, locked_pic, the title logo
#define UI_MAX_IMAGES 64
typedef struct {
	const char *sheet;
	short locked, logo;
	short sizes[UI_MAX_IMAGES][2];
} UiGfx;
extern const UiGfx ui_gfx;

// A projectile clip ("fireball", "lightning") frame by frame, from where it
// is attached to its removeMovieClip(): its picture (in its sheet, x and y =
// its top-left corner) and its bounds, from the clip's origin, unmirrored.
typedef struct { short image; float x, y; bool hits; Rect bounds; } ShotFrame;
// stays: it stops on its last frame, until another takes its place
typedef struct { const char *sheet; const ShotFrame *frames; int count; bool stays; } ShotGfx;
extern const ShotGfx shot_gfx[SHOT_COUNT];

// every character of the original (only the playable ones are loaded)
extern const CharGfx char_gfx[];
extern const int char_gfx_count;

// a character's animations by its id (CharStats.id), NULL if there are none
const CharGfx *charGfx(const char *id);
// the image a pose shows posetime frames after it started (-1: none)
int animImage(const CharGfx *g, Pose pose, int posetime, bool onground);
// the middle of that image, from the feet (facing right); 0 without an image
float animCenter(const CharGfx *g, Pose pose, int posetime, bool onground);
// the frames of a pose's animation, and how it ends
int animLength(const CharGfx *g, Pose pose);
// the clip's bounds that frame (what hitTest() tests), facing right
Rect animBody(const CharGfx *g, Pose pose, int posetime, bool onground);

#endif
