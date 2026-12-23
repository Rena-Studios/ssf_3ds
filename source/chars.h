#ifndef CHARS_H
#define CHARS_H

#include "char_ids.h"

// A character's settings, as the VS Mode character select gives them to the
// player clip (_parent.playerN.maxmove = ... in the FLA, Page "VS Mode").
typedef struct {
	const char *name;      // p1name
	const char *id;        // its clip's name ("mario")
	const char *sound;     // player1character: its sounds are "<sound>1" to "<sound>7"
	const char *voice;     // the narrator's "select_<voice>"
	float maxmove;         // top running speed
	float maxjump;         // jump speed (negative is up)
	int jumpdamage;
	float turnaround;      // speed given back when turning while running fast
	int recoveryrate;      // frames in "hurt"
	int smash;             // forward attack damage
	int normal;            // neutral attack damage
	int air;               // up/down attack damage
	int revdamage;         // down + attack on the ground
	float revspeed;        // its dash speed (0: an attack in place)
	float healthdivision;  // knockback = health / healthdivision
	float attackboost;     // speed added each frame of an attack
	int attackspace;       // frames between two attacks
	int attacklength;      // frames of an attack
	float slow;            // speed kept when an attack starts
	float speedup;         // acceleration
	float speeddown;       // deceleration
	int jumptimes;         // jumps before landing

	// Zelda and Sheik, Kirby and Meta Knight: the character it becomes (-1:
	// none) once it has been in a pose that many frames
	int becomes, becomespose, becomesframe;
	float becomedivision;  // healthdivision when another becomes it
} CharStats;

extern const CharStats chars[CHAR_COUNT];

// the CPU's level (1 to 9): the "Lvl" chip of VS Mode
typedef struct {
	float attackrange, jumprange, chanceattack, revchance, jumpchance, followchance;
} CpuLevel;

extern const CpuLevel cpu_levels[10]; // [0]: Training's

// without its animations (they're all in the game), a character is a block this size
#define BLOCK_W 24
#define BLOCK_H 38

#endif
