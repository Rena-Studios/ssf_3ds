#ifndef RECORDS_H
#define RECORDS_H

#include <stdbool.h>
#include "fighter.h"

// The save ("ssfsavedata"): the original's records, in the original's order.

// records.misc
enum {
	MISC_POWERCOUNT, MISC_POWERTIME, MISC_PLAYTIME, MISC_SINGLETIME, MISC_VSTIME, MISC_TIMEMATCHES, MISC_STOCKMATCHES,
	MISC_CONTESTS, MISC_RESETS, MISC_CHARACTERS, MISC_MAPS, MISC_COMPLETE,
	MISC_BATTLEFIELD, MISC_FINALDESTINATION, MISC_CLASSIC, MISC_ALLSTAR, // open or not
	MISC_COUNT
};
// records.<character>; the scores of the modes are -1 until there's one (null)
enum {
	REC_OPEN, REC_TARGETS, REC_ADVENTURE, REC_CLASSICMODE, REC_ALLSTARMODE, REC_MAN10, REC_MAN100, REC_MINUTE3, REC_MINUTE15,
	REC_CRUEL, REC_BURLY, REC_KOS, REC_FALLS, REC_SDS, REC_PLAYPERCENT, REC_GIVEN, REC_RECOVERED, REC_PEAK, REC_MATCHES,
	REC_VICTORIES, REC_TIME, REC_TAKEN, REC_COUNT
};

#define RECORD_CHARS 28
#define NAME_LENGTH 16
#define SPECIAL_LENGTH 1024
typedef struct {
	char name[NAME_LENGTH + 1]; // empty: a new game
	double misc[MISC_COUNT];
	double chars[RECORD_CHARS][REC_COUNT]; // in the records' order (record_ids)
	char special[SPECIAL_LENGTH]; // the log of what was won, the last lines
} Save;
extern Save save;

// the characters in the records' order (chars.c's ids), and their full names
extern const char *const record_ids[RECORD_CHARS], *const record_names[RECORD_CHARS];

void saveLoad(void); // a new one when there is none, or it can't be read
bool saveWrite(void);
void saveErase(void);
int recordOf(int character); // a character's place in the records (Sheik's is Zelda's, Meta Knight's Kirby's)

// The unlocks: they all come from the single player modes. ALL_OPEN opens
// everything whatever the save says, to test.
#ifndef ALL_OPEN
#define ALL_OPEN 0
#endif
bool characterOpen(int character);
bool stageOpen(int stage);
// gamePercent()
void savePercent(void);
// updateDate(): a line in "Special"
void saveNote(const char *text);

// Who comes once a mode is cleared ("checkcond", "checkcond2", "Target Check",
// the 100-Man and 3-Minute melees): a character to beat to unlock it, or -1
typedef enum { WON_ADVENTURE, WON_CLASSIC, WON_TARGETS, WON_MAN100, WON_MINUTE3 } Won;
int challengerAfter(Won won, int character, bool lost, bool alllives, int difficulty); // 2: "Normal" and up
// a stage or a mode opened by the last thing done ("checkearnings"), its text, or NULL
const char *earningsAfter(bool allstar);
const char *unlockName(int character); // as its page says it

// a match's records, every frame, and when it ends. The single player modes
// only count the time, the KOs and the damage.
void recordsStart(const Match *m, bool vs);
void recordsStep(const Match *m);
void recordsEnd(const Match *m, int winner);

// the results' list of a player ("p1p"), and its score
typedef struct { bool level, veryhard; int mode; } Clear; // mode: 1 Classic, 2 Adventure, cleared
int resultsList(const Match *m, int player, Clear clear, char *text, int size);

#endif
