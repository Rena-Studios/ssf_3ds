#ifndef SFX_H
#define SFX_H

#include <stdbool.h>

// Raw 16-bit mono 22050 Hz (romfs:/sfx/<name>.pcm): the menus and the
// narrator by tools/convert_sfx.sh, the rest by tools/fla/export_sounds.py
// (named as the original attaches them).
typedef enum {
	SFX_PUNCH1, SFX_PUNCH2, SFX_PUNCH3, SFX_PUNCH4, SFX_PUNCH5,
	SFX_CROWD, SFX_P1DEFEAT, SFX_CPUDEFEAT,
	SFX_READY, SFX_GO, SFX_GAME,
	SFX_SELECTMENU, SFX_HIGHLIGHT, SFX_BACK,
	SFX_DEATH, SFX_PAUSE, SFX_BEEP,
	SFX_WINNERIS, SFX_TEAM1, SFX_TEAM2, SFX_NOCONTEST, SFX_CHEER, SFX_BOO, SFX_CHOOSE,
	// the items', in the order of ISND_... (source/fighter.h)
	SFX_ITEMAPPEAR, SFX_ITEMPICKUP, SFX_ITEMTHROW, SFX_ITEMTOSS, SFX_BOMBEXPLODE, SFX_BOMBCLICK, SFX_SABER, SFX_BATHIT, SFX_FANHIT,
	SFX_FLIPPER, SFX_FIREBURN, SFX_HEALTHGAIN,
	// the single player modes'
	SFX_VERSUS, SFX_MELEE, SFX_CONTINUE, SFX_GAMEOVER, SFX_CONGRATS, SFX_ALLSTAR, SFX_TRAINING, SFX_MASTERLAUGH, SFX_CRAZYLAUGH,
	SFX_MASTERSHOOT, SFX_MASTERCRUSH, SFX_MASTERPOKE, SFX_MASTERDEAD, SFX_RACE, SFX_TARGETHIT, SFX_FAILURE, SFX_COMPLETE,
	SFX_NEWRECORD, SFX_LIFEGET, SFX_SHELLHIT, SFX_HOWTO,
	SFX_COUNT
} Sfx;

// Without the DSP firmware (sdmc:/3ds/dspfirm.cdc) the game stays silent.
bool sfxInit(void);
void sfxExit(void);
void sfxPlay(Sfx s);
int sfxLength(Sfx s); // in 60ths of a second (0: silent)

// A character's seven sounds, "<name>1" to "<name>7": jump, normal attack,
// shoot (the down move), forward attack, turn (skidding), up attack, down
// attack. Loaded for a fight: a bank per player, and per character it becomes.
#define SFX_BANKS 8
// extra: two more, its animations' (NULL: none). name NULL: empties it.
void sfxLoadBank(int bank, const char *name, const char *const extra[2]);
void sfxPlayBank(int bank, int n); // n: 1 to 9
// the narrator's "select_<name>", loaded when it's played
int sfxPlaySelect(const char *name); // how long it is, in 60ths of a second

#endif
