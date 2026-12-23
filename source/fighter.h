#ifndef FIGHTER_H
#define FIGHTER_H

#include <stdbool.h>
#include "chars.h"
#include "level.h"
#include "stage.h"

// SSFplayer1.as to SSFplayer4.as, one struct per player. The original moves
// the whole stage around player 1 and moves players 2 to 4 themselves; here
// every player moves and the camera follows. x is the middle of the body, y
// its feet. speed and jump are the original's: x += speed, y += jump.

typedef struct {
	bool up, down, left, right;
	bool control; // the attack key (P)
	bool space;   // the jump key (O)
} PadState;

// the animation the player clip would show (gotoAndPlay labels)
typedef enum {
	POSE_STAND, POSE_RUN, POSE_DUCK, POSE_JUMP, POSE_FALL,
	POSE_ATTACK_NORMAL, POSE_ATTACK_FORWARD, POSE_ATTACK_UP, POSE_ATTACK_DOWN,
	POSE_ROLL, POSE_HURT,
} Pose;

typedef enum { MOVE_NONE, MOVE_NORMAL, MOVE_FORWARD, MOVE_UP, MOVE_DOWN, MOVE_REV } Move;

// what happened this frame, for the sounds and effects
enum {
	FEV_JUMP = 1, FEV_ATTACK = 2, FEV_HURT = 4, FEV_DEATH = 8, FEV_DEFEAT = 16, FEV_TURN = 32,
	FEV_CROWD = 64, // _parent.crowd.start(): landing at 300% or more after a hit
};

// the character's sounds ("<character>1" to "<character>7")
enum { VOICE_JUMP = 1, VOICE_NORMAL, VOICE_SHOOT, VOICE_FORWARD, VOICE_TURN, VOICE_UP, VOICE_DOWN };

struct CharGfx;

// A projectile (_parent.p1attackbox): the clip a script attaches with
// attachMovie(). One per player: a new one replaces the last.
typedef struct {
	bool on;
	int kind;    // SHOT_FIREBALL...
	int t;       // its frame
	float x, y;  // its origin
	bool mirrored; // _xscale *= -1
} Shot;

// An item (source/item.h): its clip's frame, and the frames of the clips inside
#define MAX_ITEMS 30
typedef struct {
	bool on, playing;
	int kind, t, pict, atkt;
	float x, y;
	bool mirrored;
	bool pickedup, active, onground;
	bool thrown;  // the first script's onEnterFrame has been replaced
	bool bombset, done;
	int player;   // who holds it or threw it, 1 to 4 (0: nobody)
	char facing;  // where it was thrown: 'l', 'r' (0: never)
	int wait, uses, timer, restore, damage;
} Item;

// the items' sounds, bits of Match.itemsounds
enum {
	ISND_APPEAR, ISND_PICKUP, ISND_THROW, ISND_TOSS, ISND_EXPLODE, ISND_CLICK, ISND_SABER, ISND_BAT, ISND_FAN,
	ISND_FLIPPER, ISND_FIRE, ISND_HEAL, ISND_COUNT
};

// what the results count (_root.p1airamount...)
typedef struct { int airs, smashes, normals, attacks, dashes, turns, crouches, jumps, crowds, hurts, hits; } Stats;

typedef struct Fighter {
	int index; // 0 to 3
	bool exist;
	int target; // the CPU's: who it goes after ("target")
	const CharStats *st; // its settings
	int ch;              // who it is, in chars[] (Multi-Man's fighters all have the same settings)
	const struct CharGfx *gfx; // its animations (NULL: none), for the poses' ends and turning
	const struct CharGfx *icon; // whose stock icon the meter shows: Meta Knight keeps Kirby's
	bool cpu;
	int level;
	float scale;      // its clip's _xscale, _yscale (1: 100)
	float newone;     // the ground's _y less its clip's _y, standing on it
	float knockback, knockup;
	bool disable;     // Master Hand holds player 1: no moving, jumping or falling
	PadState pad;

	float x, y, speed, jump;
	bool onground, jumping, falling, falldown;
	bool back; // back from a KO, neither landed nor hit yet: the top is no KO
	bool movingright, movingleft, facingright;
	bool attacking, ducking, rev, rolling, hurt, cliff;
	bool vulnerable; // false during an attack (the original's name)
	int attackdelay, jumpdelay, jumps, hurtdelay, runwait;
	float downcount, temprun;
	int damage;      // the damage of the attack going on
	Move move;
	char hitdirection; // 'l', 'r', 'u', 'd'

	int health, lives, lasthit, kills, deaths, suicides, points;
	int score;      // the frame of "+1" (1 to 32) or "-1" (33 to 64) over its meter, 0: none
	int holding;    // an index in Match.items, or -1
	int throwwait, pickupwait;
	int attacktype; // the CPU's last idea of an attack (LABEL_NORMAL...), for the items
	int healed, given, taken, maxdamage; // damage, for the records
	Stats stats;
	bool fading, dead;
	int alpha; // 0 to 100
	char death_side; // 'l', 'r', 't', 'b': the last blast line crossed

	// the label the character clip is on, set where the original calls running(),
	// standing(), jumpa()... (frames at 30 a second since it was set)
	unsigned voices; // the character's sounds started this frame: 1 << VOICE_...
	int punch;       // punch1 to punch5 when hurt this frame (0: none)
	Pose pose;
	int posetime;
	bool loadpending; // a pose's clip with an onClipEvent(load) was just made
	Shot shot;
	unsigned events;
	float healthdivision; // st's, until it becomes another and back
	// player 1: its clip's _x, _y in the battle clip. The stage moves around it:
	// only turning moves it (_x -= _width, _x += _width).
	float clipx, clipy;
} Fighter;

// the VS options' team games ("setgameto"), in the original's order
typedef enum { GAME_FFA, GAME_2V2_12, GAME_2V2_13, GAME_1V3_1, GAME_1V3_2, GAME_1V3_3, GAME_2V1V1, GAME_1V1V2, GAME_COUNT } GameType;
extern const char *const game_names[GAME_COUNT]; // "gametype"
extern const signed char game_teams[GAME_COUNT][MAX_PLAYERS]; // each player's team

// --- the single player modes' fights (source/level.c, source/boss.c) ---

// what ends it, besides the time
typedef enum {
	RULE_VS,       // the last side standing: matchWinner()
	RULE_KO,       // player 1 out: lost; all the others out: won
	RULE_KO_SLOW,  // Adventure's Peach's Castle: lost only once players 3 and 4 are out too
	RULE_GOAL,     // the level's goal, or player 1 out
	RULE_TARGETS,  // the eight targets
	RULE_HANDS,    // Master Hand (and Crazy Hand, in Adventure)
	RULE_CROWD,    // Multi-Man: the fighters who fall are replaced, up to setup.crowd of them (0: no end)
	RULE_WAITING,  // All-Star's waiting room: its door; player 1 can't be out
	RULE_TRAINING, RULE_HOWTO, // no end
} Rule;

#define MAX_CROWD 100
typedef struct {
	bool on, dead, facingright, flipped, onground, leftstuck, rightstuck;
	int kind, t;  // t: its stance's frame, or since it died
	float x, y;
} Enemy;
#define MAX_ENEMIES 27
typedef struct { int t, broken; } Target; // its frame on its path; since it was hit (0: whole)

// Master Hand (0) and Crazy Hand (1)
typedef struct {
	bool exist, dead, attacking, vulnerable, stopped, bam, hit;
	float x, y, originx, originy, speed, wait, standby;
	int health, halfhealth, damage;
	int script;   // the frame whose script's onEnterFrame runs (-1: none)
	int punchwait, deadtime;
	int frame, inner; // its clip's frame, and the one of the clip inside when it's stopped
} Hand;
enum { HSND_SHOOT, HSND_CRUSH, HSND_POKE, HSND_BOOM, HSND_PUNCH, HSND_DEAD, HSND_LAUGH, HSND_COUNT };

// a match as VS Mode sets it up
typedef struct {
	const Stage *stage;
	GameType game;
	bool uselives, timer; // "usinglives", "timer": at least one
	int lives, minutes;
	float knock;          // "knockback" and "knockup", always the same
	bool names;           // "displaynames"
	float itemchance;     // 0 (off) to .5
	int respawn;          // "healthreset": the damage they start and come back with
	// player 1 always exists. The rest is the single player modes' (0: as usual)
	struct { bool exist, cpu; int character, level; int lives; float healthdivision, knock, scale, newone; } p[MAX_PLAYERS];
	Rule rule;
	const Level *extra;      // enemies, goal
	const TargetSet *targets;
	bool countup;            // the clock counts the time taken
	bool overrange;          // Adventure: player 1 comes back over the "range"
	bool noneutral;          // the CPUs have no neutral attack
	bool keephealth;         // All-Star's waiting room
	int difficulty;          // 0 to 4 (Master Hand's health)
	int crowd;               // RULE_CROWD: how many in all
	short queue[MAX_CROWD];  // who they are, in the original's numbers (crowd_ids, from 1)
	unsigned unlocked;       // which of them are: 1 << (number - 1)
	bool crowdstats;         // they all have the same settings, whoever they are
	int hands;               // how many
} MatchSetup;

typedef struct {
	const Stage *stage;
	Fighter f[MAX_PLAYERS]; // the ones who aren't there: exist false, dead
	GameType game;
	bool uselives, timer, names;
	int lives, respawn;
	float knockback, knockup;
	int minutes, seconds, hundredths; // the clock
	Item items[MAX_ITEMS];
	float itemchance;
	int itemwait, itemnext;
	unsigned itemsounds; // started this frame: 1 << ISND_...
	Rule rule;
	const Level *extra;
	bool countup, overrange, noneutral, keephealth, crowdstats;
	int totalseconds;
	Enemy enemies[MAX_ENEMIES];
	Target targets[TARGETS];
	const TargetSet *targetset;
	int targetsdown;         // broken all the way
	Hand hands[2];
	unsigned handsounds;     // started this frame: 1 << HSND_...
	unsigned enemysounds;    // 1: a shell, 2, 16, 32: a punch, 4: a target, 8: a life
	bool safe;               // the hands are dead: the blast lines are gone
	int crowd, crowdnext;    // the "i" of the battle clip
	short queue[MAX_CROWD];
	unsigned unlocked;
	int newplayer;           // who was just replaced, 1 << index
	float lifetime;          // seconds on the place that gives a life
	bool lifegot, won, lost;
	bool clockon, timeup, beep; // beep: the last ten seconds' "timebeep" this frame
} Match;

void matchStart(Match *m, const MatchSetup *setup);
// two players, three lives, the original's defaults
void matchInit(Match *m, const Stage *s, int c1, int c2, bool cpu1, bool cpu2, int level1, int level2);
// one frame of the original (30 per second)
void matchStep(Match *m);
// Who won: -1 while it's on, WIN_DRAW, or the first player of the winning team.
enum { WIN_DRAW = MAX_PLAYERS };
int matchWinner(const Match *m);
bool sameTeam(const Match *m, int a, int b);

// what the single player modes add to a frame (source/level.c)
extern const char *const crowd_ids[28];
// who a number is: past 13 only if it's unlocked, else 14 less
int crowdCharacter(int number, unsigned unlocked);
// the same for the three first ones, always among the first 13 (or -1)
int crowdFirst(int number, bool classic);
void levelStart(Match *m, const MatchSetup *setup);
void levelBefore(Match *m); // before the players
void levelStep(Match *m);   // after them
// checkhit() for player 1, against the enemies and the hands
void levelHit(Match *m, Fighter *f);
Box enemyStance(const Enemy *e);
Box targetBox(const Match *m, int i);
void handsStart(Match *m, const MatchSetup *setup); // source/boss.c
void handsStep(Match *m);
bool handAttackBox(const Hand *h, int which, Box *b);

// what to add to a position to have it in the battle clip, where the stage
// moves around player 1
void matchView(const Match *m, float *dx, float *dy);
// a player's clip's _x, _y in the battle clip
void matchClip(const Match *m, int i, float *x, float *y);

// the attack box this frame, if the player's animation has one
bool fighterAttackBox(const Fighter *f, Box *b);
// the box of its projectile, if one is out and has something in it this frame
bool fighterShotBox(const Fighter *f, Box *b);
// the player clip's bounds (what attack boxes are tested against)
Box fighterBody(const Fighter *f);
// the player clip's _x and _y, on the stage
float fighterX(const Fighter *f);
float fighterTop(const Fighter *f);
Box fighterFeet(const Fighter *f);
// it becomes someone else, where it is (Multi-Man's next fighter)
void fighterReplace(Match *m, Fighter *f, int character);
// a CPU's own settings for a fight by the original's number (Multi-Man, All-Star)
extern const CharStats crowd_stats;
// hit by an item: player is who threw it, 1 to 4 (0: nobody)
void fighterHurt(Match *m, Fighter *f, int damage, int player, char direction);

void ssfSeed(unsigned s);
float ssfRandom(void); // Math.random()

#endif
