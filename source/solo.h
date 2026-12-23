#ifndef SOLO_H
#define SOLO_H

#include "fighter.h"
#include "records.h"

// The single player modes, from the page after the character select to the
// credits: which level comes next, who's in it, what's won. main.c shows the
// steps; this decides them. The names are the original's.

typedef enum {
	MODE_CLASSIC, MODE_ADVENTURE, MODE_ALLSTAR, MODE_TARGETS, MODE_MAN10, MODE_MAN100, MODE_MINUTE3, MODE_MINUTE15, MODE_CRUEL, MODE_BURLY,
	MODE_TRAINING, MODE_HOWTO, // (How to Play: Mario and someone who stands there)
} Mode;

typedef enum {
	STEP_PAGE,       // a level's page ("Click to begin")
	STEP_FIGHT,
	STEP_CLEAR,      // "Complete!" and the bonuses
	STEP_BONUS,      // the same after the targets
	STEP_CONTINUE,   // "Continue?"
	STEP_ENDING,     // the ending's music, on an empty page
	STEP_CONGRATS,
	STEP_CHALLENGER, // "Warning, challenger approaching"
	STEP_UNLOCKED,   // the character is won
	STEP_EARNED,     // a stage or a mode is won
	STEP_CREDITS,
	STEP_TITLE,
	STEP_SELECT,     // back to the character select
} Step;

// the three opponents to come, the player's own (and Training's opponent)
typedef struct {
	Mode mode;
	Step step;
	int character;
	int difficulty;  // 0 "Very Easy" to 4 "Very Hard"
	int initiallives, lives; // p1lives
	int score;       // totalscore
	int level;       // the one going on, from 0
	bool lost;       // a continue was used
	bool waiting;    // All-Star's room, before each fight
	int order[28];   // All-Star's opponents
	int arrnum, hearts, health;
	int challenger;  // who's being fought to be unlocked, or -1
	Won won;         // what brought it
	const char *earned; // STEP_EARNED, STEP_UNLOCKED: the text
	bool success, record; // the last fight: won, and the best so far
	int foe, foelevel, stage; // Training's
} Solo;
extern Solo solo;

extern const char *const difficulty_names[5];

void soloStart(Mode mode, int character, int difficulty, int lives);
// the page of the step (solo_pages[]), or -1
int soloPage(void);
// who stands on it: 1 the player, 2 to 4 the others
int soloActor(int who);
// STEP_FIGHT: the fight; which of hud.h's places its meters have, its music
void soloSetup(MatchSetup *setup);
void soloStarted(Match *m); // what's set once it's made
int soloHud(void);
const char *soloMusic(void);
// the counter over the fight (overlays[]), or -1, and what it says
int soloCounter(const Match *m, int *count);
// All-Star's room: who comes next
int soloNext(int foes[MAX_PLAYERS - 1]);
// the clock's modes and the targets: a voice and the crowd, not "Game!"
bool soloShort(void);
// The fight is over (m->won or lost): what it changes, before what follows is
// shown. points: the bonuses' (resultsList()).
void soloEnd(const Match *m, int points);
// on to the next step (the button of a page, or the end of a music); for
// STEP_CONTINUE: continue, or not
void soloGo(bool yes);
// what the list says first (resultsList())
Clear soloClear(void);

#endif
