// Super Smash Flash 3DS. The original's screens (source/screen.h) with the
// buttons for its mouse: the intro, the menus, the character selects, the VS
// options, the stage select, the fight and its results, and the single player
// modes' pages (source/solo.h decides what comes next). The fight's logic runs at
// the original's 30 frames a second; the screens are drawn at 60.
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "fighter.h"
#include "fighter_gfx.h"
#include "hud.h"
#include "item.h"
#include "music.h"
#include "net.h"
#include "records.h"
#include "screen.h"
#include "roster.h"
#include "sfx.h"
#include "solo.h"

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif
#ifndef BUILD_COMMIT
#define BUILD_COMMIT "?"
#endif

// The linear heap (textures, sounds): 32 MB at most by default. Four of the
// biggest characters on the biggest stage are over it; an Old 3DS has 64 MB in all.
u32 __ctru_linear_heap_size = 44 << 20;

typedef enum { SC_INTRO, SC_TITLE, SC_MENU, SC_SELECT, SC_OPTIONS, SC_LEVELS, SC_FIGHT, SC_RESULTS, SC_SOLO, SC_VOICE, SC_GAMEOVER, SC_CREDITS, SC_ROOMS, SC_JOINING } Scene;

static Scene scene = SC_INTRO;
static unsigned frame;
static int scenetime; // frames since the scene started

// the menus
static int menu, item = 1, moving, nextmenu; // moving: the frame of the buttons' fall
static int recordchar, scroll;

// The character select: player 1 plays, the others are the CPU's or nobody.
// (The original also lets them be human, on the same keyboard.) Its page is the
// VS one or a single player mode's.
static int page = PAGE_SELECT_VS;
static int cursor[MAX_PLAYERS]; // characters on the grid (tiles)
static bool chosen[MAX_PLAYERS];
static int picking; // whose character is being chosen; MAX_PLAYERS: ready
static int hover; // frames spent ready

// the match to come, with the VS options' defaults
static MatchSetup setup = {
	.uselives = true, .lives = 3, .minutes = 2, .knock = 1, .names = true, .itemchance = .5f,
	.p = { {.exist = true, .level = 1}, {.exist = true, .cpu = true, .level = 1}, {.cpu = true, .level = 1}, {.cpu = true, .level = 1} },
};
static int option; // the option pointed at
static int difficulty = 2, sololives = 3; // the single player modes' ("Normal")
static int stagecursor = STAGE_GREENHILLS;

// the fight
static MatchSetup now; // as VS's options or a single player mode set it up
static bool solofight;
static bool inHowto(void) { return solofight && solo.mode == MODE_HOWTO; }
static Match match;
static Camera camera;
static int fightphase; // 0 "Ready", 1 "Go", 2 fight, 3 game
static int phasetime;
static bool paused;
static int pausehold; // "reset": 3 seconds with the pause held is a no contest
static int blow, blowwait; // the KO blast's frame (0: none)
static int winner;
#define WIN_NOCONTEST (WIN_DRAW + 1)
static int fightchar[MAX_PLAYERS]; // who each player started as (chars[])
static char lists[MAX_PLAYERS][1024]; // the results' ("p1p"...)
static int scores[MAX_PLAYERS];
static int howtopage; // How to Play's
static int trainitem, wait; // Training's item; frames left of SC_VOICE
static bool yes = true; // "Continue?"
static void enterStep(void);

// the match with other consoles (net.h), or NET_OFF; its player here is net.me
static NetKind netroom;
static int netmatch, netframe, netstall; // the last one started, its frame, the time spent waiting
static bool netquit; // "leave?"
static char netmessage[64]; // what's gone wrong, under the menu
static void netSays(const char *why) { snprintf(netmessage, sizeof netmessage, "%s", why ? why : ""); }
static void netChoice(int to);
static void netSelectUpdate(u32 down);
static void netSelectBottom(void);
static void netToRoom(const char *why);
static void netLeaveRoom(const char *why);

static const u32 white = COL(255, 255, 255, 255), grey = COL(200, 200, 220, 255), dim = COL(150, 150, 170, 255);

static void go(Scene s) {
	scene = s;
	scenetime = 0;
	scroll = 0;
}

// keys pressed, and the D-Pad's again while it's held
static u32 repeatKeys(u32 down, u32 held) {
	static int t;
	u32 pad = held & (KEY_LEFT | KEY_RIGHT);
	t = pad ? t + 1 : 0;
	return down | (t > 20 && t % 4 == 0 ? pad : 0);
}

// a player's colour: its own, or its team's in a team game
static u32 colorOf(int i) { return setup.game == GAME_FFA ? player_colors[i] : team_colors[game_teams[setup.game][i]]; }

static void bottomFooter(void) {
	drawText(4, BOT_H - 16, .42f, dim, 0, "v%s (%s)", APP_VERSION, BUILD_COMMIT);
	drawText(BOT_W - 4, BOT_H - 16, .42f, dim, C2D_AlignRight, "Renalee5");
}

static void menuMusic(void) {
	if (musicPlaying()) return;
	musicVolume(1);
	// menu2 half of the time once everything is won
	musicPlay(NULL, save.misc[MISC_COMPLETE] >= 100 && rand() % 2 ? "romfs:/music/menu2.ogg" : "romfs:/music/menu1.ogg");
}

static void field(const TextField *f, int n, const char *var, const char *text) { screenText(screenField(f, n, var), text, 0); }

// --- the intro and the title ---

static void openMenu(int m, int i) {
	menu = m;
	item = i;
	moving = 0;
	go(SC_MENU);
}

static void introUpdate(u32 down) {
	if (scenetime / 2 < INTRO_FRAMES - 1 && !(down & (KEY_A | KEY_START))) return;
	go(SC_TITLE);
}

static void introTop(void) {
	int t = scenetime / 2 < INTRO_FRAMES ? scenetime / 2 : INTRO_FRAMES - 1;
	drawRect(0, 0, TOP_W, TOP_H, 0xff000000 | intro[t].back);
	for (int i = 0; i < 3; i++) screenPic(&intro_pics[i], intro[t].texts[i].x, intro[t].texts[i].y, intro[t].texts[i].alpha);
}

static void titleUpdate(u32 down) {
	if (!(down & (KEY_START | KEY_A))) return;
	sfxPlay(SFX_SELECTMENU);
	menuMusic();
	// (the original asks for a name before the intro)
	if (save.name[0]) openMenu(MENU_MAIN, 1);
	else openMenu(MENU_NEWGAME, 0);
}

static void titleTop(void) {
	screenBackground();
	// "Click Anywhere to begin": 11 frames on, 11 off
	if (scenetime / 2 % 22 < 11) screenPic(&menu_pics[PIC_BEGIN], title_begin[0], title_begin[1], 1);
}

static void titleBottom(void) {
	panelGrid();
	label(FONT_TITLE, BOT_W / 2, 46, 2, white, "Press A or START");
	label(FONT_BODY, BOT_W / 2, 92, 2, white, "A port of Super Smash Flash (2006)\nby McLeodGaming");
	label(FONT_BODY, BOT_W / 2, 146, 2, grey, "Characters and sounds belong to their owners.\nNot affiliated with Nintendo.");
	bottomFooter();
}

// --- the menus ---

enum { GO_HOSTLOCAL = 90, GO_JOINLOCAL, GO_HOSTONLINE, GO_JOINONLINE, GO_HOWTO = 99, GO_PAGE = 100 }; // a menu, How to Play, or GO_PAGE + a page
// the bottom screen's picture (the port's own, as the texts under it): a character
// in a move, two, four, one against a crowd, everyone, one with targets
typedef enum { ART_HERO, ART_DUEL, ART_FOUR, ART_CROWD, ART_ROSTER, ART_TARGETS } Art;
typedef struct { short menu, item; const char *description, *next; short to; const char *title; Art art; const char *about; } MenuItem;
// each button's rollOver texts and where it leads
static const MenuItem menu_items[] = {
	{MENU_MAIN, MAIN_ONE_PLAYER, "Solo Smash!", "Regular Match\nStadium\nTraining", MENU_SINGLEPLAYER,
		"1-P Mode", ART_HERO, "Play on your own.\nClassic, Adventure and All-Star, the Stadium's\nmini-games, and Training to learn the moves."},
	{MENU_MAIN, MAIN_VS_MODE, "Multiplayer battles!", "Melee", MENU_VS,
		"VS. Mode", ART_DUEL, "Two to four fighters, by lives or by time,\non your own or in teams. Against the CPU,\nor with friends nearby and online."},
	{MENU_MAIN, MAIN_OPTIONS, "Game Setup.", "Name Entry\nErase Data\nAbout", MENU_OPTIONS,
		"Options", ART_HERO, "Change your name, read about the game,\nor erase everything and start again."},
	{MENU_MAIN, MAIN_DATA, "View Game Records.", "Archives\nMelee Records\nSpecial", MENU_GAMEDATA,
		"Data", ART_ROSTER, "Your records with each character, what\nyou've unlocked, and How to Play."},
	{MENU_SINGLEPLAYER, SINGLEPLAYER_REGULAR, "Multiple Levels of Standard Smash.", "Classic\nAdventure\nAll Star", MENU_SINGLEMODE,
		"Regular Match", ART_HERO, "The three long roads: Classic, Adventure\nand All-Star. Clear them to unlock\nnew fighters."},
	{MENU_SINGLEPLAYER, SINGLEPLAYER_STADIUM, "Mini-game testing ground.", "Target Test\nMulti-Man Melee", MENU_STADIUM,
		"Stadium", ART_TARGETS, "Short challenges, a record to beat in each:\nbreak the targets, or hold out\nagainst the crowd."},
	{MENU_SINGLEPLAYER, SINGLEPLAYER_TRAINING, "Free training for honing skills.", "", GO_PAGE + PAGE_SELECT_TRAINING,
		"Training", ART_DUEL, "Pick your opponent, bring out any item\nand take your time. Nothing is counted."},
	{MENU_SINGLEMODE, SINGLEMODE_CLASSIC, "Defeat each foe to advance.", "", GO_PAGE + PAGE_SELECT_CLASSIC,
		"Classic", ART_DUEL, "Eight levels in a row, against teams,\ngiants and crowds. Someone's hand is waiting\nat the end."},
	{MENU_SINGLEMODE, SINGLEMODE_ADVENTURE, "Battle through various stages.", "", GO_PAGE + PAGE_SELECT_ADVENTURE,
		"Adventure", ART_HERO, "Run through the worlds the fighters come\nfrom, with their traps and their enemies.\nClearing it unlocks the most fighters."},
	{MENU_SINGLEMODE, SINGLEMODE_ALLSTAR, "Conquer enemies using limited recovery items.", "", GO_PAGE + PAGE_SELECT_ALLSTAR,
		"All-Star", ART_ROSTER, "Everyone, one after another, on one life.\nThree hearts to share out between the fights:\nuse them well."},
	{MENU_STADIUM, STADIUM_TARGETS, "Smash eight targets!", "", GO_PAGE + PAGE_SELECT_TARGETS,
		"Target Test", ART_TARGETS, "Break every target as fast as you can.\nYour best time is kept for each character."},
	{MENU_STADIUM, STADIUM_MULTIMAN, "Fight for your life! Fight!", "10-Man Melee\n100-Man Melee\n3 Minute Melee\n15 Minute Melee\nCruel Melee\nBurly Brawl Melee", MENU_MULTIMAN,
		"Multi-Man Melee", ART_CROWD, "One against the crowd.\nSix ways to be outnumbered."},
	{MENU_MULTIMAN, MULTIMAN_MAN10, "Quickly defeat 10 opponents.", "", GO_PAGE + PAGE_SELECT_MAN10,
		"10-Man Melee", ART_CROWD, "Ten opponents.\nThe faster, the better."},
	{MENU_MULTIMAN, MULTIMAN_MAN100, "100 enemies! Can you defeat them all?", "", GO_PAGE + PAGE_SELECT_MAN100,
		"100-Man Melee", ART_CROWD, "A hundred opponents, a few at a time.\nBeat them all for a surprise."},
	{MENU_MULTIMAN, MULTIMAN_MINUTE3, "KO as many foes as you can in 3 minutes.", "", GO_PAGE + PAGE_SELECT_MINUTE3,
		"3-Minute Melee", ART_CROWD, "Three minutes to knock out\nas many of them as you can."},
	{MENU_MULTIMAN, MULTIMAN_MINUTE15, "KO as many foes as you can in 15 minutes.", "", GO_PAGE + PAGE_SELECT_MINUTE15,
		"15-Minute Melee", ART_CROWD, "A quarter of an hour without a rest.\nHow many can you take down?"},
	{MENU_MULTIMAN, MULTIMAN_CRUEL, "The toughest enemies around and no items!", "", GO_PAGE + PAGE_SELECT_CRUEL,
		"Cruel Melee", ART_CROWD, "The toughest opponents, and no items.\nEven one KO is a feat."},
	{MENU_MULTIMAN, MULTIMAN_BURLY, "Swarms of a randomly selected character!", "", GO_PAGE + PAGE_SELECT_BURLY,
		"Burly Brawl", ART_CROWD, "One character, picked at random,\nand far too many of them."},
	{MENU_VS, VS_MELEE, "Standard Smash", "", GO_PAGE + PAGE_SELECT_VS,
		"Melee", ART_FOUR, "Up to four fighters on this console: you, and\none to three CPUs from level 1 to 9. Choose\nthe rules, the teams, the items and the stage."},
	{MENU_VS, VS_LOCAL, "With the consoles around you.", "Create a Room\nJoin a Room", MENU_LOCAL,
		"Local Play", ART_DUEL, "Two to four consoles in the same room, over\ntheir own wireless. No internet needed.\nEveryone needs the same version."},
	{MENU_VS, VS_ONLINE, "Over the internet, with an address and a code.", "Create a Room\nJoin a Room", MENU_ONLINE,
		"Online Play", ART_FOUR, "Two to four players over the internet.\nOne creates the room and gives the address\nand the code; the others join."},
	{MENU_LOCAL, LOCAL_CREATE, "You're player 1. Two to four players.", "", GO_HOSTLOCAL,
		"Create a Room", ART_FOUR, "The others will find your room in their list.\nYou choose the rules and the stage."},
	{MENU_LOCAL, LOCAL_JOIN, "Looks for the rooms around you.", "", GO_JOINLOCAL,
		"Join a Room", ART_DUEL, "Shows the rooms open around you."},
	{MENU_ONLINE, ONLINE_CREATE, "You're player 1. Two to four players.", "", GO_HOSTONLINE,
		"Create a Room", ART_FOUR, "You get an address and a code of four digits\nto give to your friends. You choose\nthe rules and the stage."},
	{MENU_ONLINE, ONLINE_JOIN, "Enter your friend's address and code.", "", GO_JOINONLINE,
		"Join a Room", ART_DUEL, "Type the address and the four digits\nyour friend sees on their screen."},
	{MENU_OPTIONS, OPTIONS_NAME, "Change Username.", "", MENU_NAMEENTRY,
		"Name Entry", ART_HERO, "Your name, as the others see it\nin Local Play and Online Play."},
	{MENU_OPTIONS, OPTIONS_ERASE, "Clear all game data.", "", MENU_ERASEDATA,
		"Erase Data", ART_ROSTER, "Your records and everyone you've unlocked.\nIt can't be undone."},
	{MENU_OPTIONS, OPTIONS_ABOUT, "About the game.", "", MENU_ABOUT,
		"About", ART_HERO, "Who made the game, and this port."},
	{MENU_GAMEDATA, GAMEDATA_ARCHIVES, "View Smash Bros. Tutorials", "How to Play", MENU_ARCHIVES,
		"Archives", ART_HERO, "How to Play is here."},
	{MENU_GAMEDATA, GAMEDATA_RECORDS, "View combat records.", "VS. Records\nMisc. Records", MENU_MELEERECORDS,
		"Melee Records", ART_DUEL, "KOs, falls, damage, time played:\nfor each character, and in all."},
	{MENU_GAMEDATA, GAMEDATA_SPECIAL, "Information on hidden elements.", "", MENU_SPECIAL,
		"Special", ART_ROSTER, "What you've unlocked, and what's happened."},
	{MENU_ARCHIVES, ARCHIVES_HOWTOPLAY, "Instructional Tutorial.", "", GO_HOWTO,
		"How to Play", ART_DUEL, "Fifteen pages to learn to move, attack and\ncome back, with an opponent to try it on."},
	{MENU_MELEERECORDS, MELEERECORDS_VSRECORDS, "Records for VS. matches.", "", MENU_VSRECORDS,
		"VS. Records", ART_HERO, "The numbers of every character."},
	{MENU_MELEERECORDS, MELEERECORDS_MISCRECORDS, "Other records.", "", MENU_MISCRECORDS,
		"Misc. Records", ART_ROSTER, "The totals of the whole game."},
};
// where Back leads (the title: -1)
static const short menu_back[MENU_COUNT][2] = { // menu, button
	[MENU_MAIN] = {-1, 0}, [MENU_SINGLEPLAYER] = {MENU_MAIN, MAIN_ONE_PLAYER}, [MENU_SINGLEMODE] = {MENU_SINGLEPLAYER, SINGLEPLAYER_REGULAR},
	[MENU_STADIUM] = {MENU_SINGLEPLAYER, SINGLEPLAYER_STADIUM}, [MENU_MULTIMAN] = {MENU_STADIUM, STADIUM_MULTIMAN},
	[MENU_VS] = {MENU_MAIN, MAIN_VS_MODE}, [MENU_LOCAL] = {MENU_VS, VS_LOCAL}, [MENU_ONLINE] = {MENU_VS, VS_ONLINE}, [MENU_OPTIONS] = {MENU_MAIN, MAIN_OPTIONS}, [MENU_GAMEDATA] = {MENU_MAIN, MAIN_DATA},
	[MENU_ARCHIVES] = {MENU_GAMEDATA, GAMEDATA_ARCHIVES}, [MENU_MELEERECORDS] = {MENU_GAMEDATA, GAMEDATA_RECORDS},
	[MENU_NAMEENTRY] = {MENU_OPTIONS, OPTIONS_NAME}, [MENU_ERASEDATA] = {MENU_OPTIONS, OPTIONS_ERASE},
	[MENU_ABOUT] = {MENU_OPTIONS, OPTIONS_ABOUT}, [MENU_VSRECORDS] = {MENU_MELEERECORDS, MELEERECORDS_VSRECORDS},
	[MENU_MISCRECORDS] = {MENU_MELEERECORDS, MELEERECORDS_MISCRECORDS}, [MENU_SPECIAL] = {MENU_GAMEDATA, GAMEDATA_SPECIAL},
	[MENU_NEWGAME] = {-1, 0},
};

// All-Star isn't on its menu until it's won
static bool menuOpen(int i) { return ALL_OPEN || menu != MENU_SINGLEMODE || i != SINGLEMODE_ALLSTAR || save.misc[MISC_ALLSTAR]; }

static const MenuItem *menuItem(void) {
	for (size_t i = 0; i < sizeof menu_items / sizeof *menu_items; i++)
		if (menu_items[i].menu == menu && menu_items[i].item == item) return &menu_items[i];
	return NULL;
}

// the console's keyboard, for the player's name; false: nothing entered
static bool askName(void) {
	SwkbdState kb;
	char name[NAME_LENGTH * 4 + 1] = "", clean[NAME_LENGTH + 1] = "";
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, NAME_LENGTH);
	swkbdSetHintText(&kb, "Your name");
	swkbdSetInitialText(&kb, save.name);
	if (swkbdInputText(&kb, name, sizeof name) != SWKBD_BUTTON_RIGHT) return false;
	// the original's font only has these
	int n = 0;
	for (const char *p = name; *p && n < NAME_LENGTH; p++) if (*p >= ' ' && *p <= '~') clean[n++] = *p;
	if (!n) return false;
	char note[96];
	if (save.name[0]) snprintf(note, sizeof note, "Username changed from %s to %s.", save.name, clean);
	else snprintf(note, sizeof note, "User name %s created.", clean);
	strcpy(save.name, clean);
	saveNote(note);
	saveWrite();
	return true;
}

static int tileChar(int i);
static int tileOf(const char *id);
static void handTo(int tile);

static void openPage(int p) {
	page = p;
	picking = 0;
	hover = 0;
	memset(chosen, 0, sizeof chosen);
	// (locked again once the save is erased)
	for (int i = 0; i < MAX_PLAYERS; i++) if (!characterOpen(tileChar(cursor[i]))) cursor[i] = tileOf("mario");
	if (!stageOpen(stagecursor)) stagecursor = STAGE_GREENHILLS;
	handTo(cursor[0]);
	go(SC_SELECT);
	sfxPlay(p == PAGE_SELECT_ALLSTAR ? SFX_ALLSTAR : p == PAGE_SELECT_TRAINING ? SFX_TRAINING : SFX_CHOOSE);
}

static void startHowto(void);

static void leadTo(int to) {
	netSays(NULL);
	if (to == GO_HOWTO) startHowto();
	else if (to >= GO_HOSTLOCAL && to <= GO_JOINONLINE) netChoice(to);
	else if (to >= GO_PAGE) openPage(to - GO_PAGE);
	else openMenu(to, menus[to].button_count > 1 ? 1 : 0);
}

static void menuGoBack(void) {
	sfxPlay(SFX_BACK);
	if (menu_back[menu][0] < 0) { musicStop(); go(SC_TITLE); }
	else openMenu(menu_back[menu][0], menu_back[menu][1]);
}

static void recordStep(int d) {
	do recordchar = (recordchar + d + RECORD_CHARS) % RECORD_CHARS; while (!save.chars[recordchar][REC_OPEN]);
	sfxPlay(SFX_HIGHLIGHT);
}

static void menuUpdate(u32 down) {
	menuMusic();
	const Menu *m = &menus[menu];
	if (moving) { // the buttons fall away, a frame of the original at a time
		if (++moving / 2 > FALL_FRAMES) leadTo(nextmenu);
		return;
	}
	if (menu == MENU_VSRECORDS) {
		if (down & (KEY_RIGHT | KEY_DOWN | KEY_R)) { recordStep(1); item = VSRECORDS_NEXT; }
		if (down & (KEY_LEFT | KEY_UP | KEY_L)) { recordStep(-1); item = VSRECORDS_PREVIOUS; }
	} else if (menu == MENU_SPECIAL) {
		if (down & KEY_DOWN) scroll++;
		if ((down & KEY_UP) && scroll > 0) scroll--;
	} else if (m->button_count > 2) {
		int d = (down & (KEY_DOWN | KEY_RIGHT) ? 1 : 0) - (down & (KEY_UP | KEY_LEFT) ? 1 : 0);
		if (d) {
			do item = (item - 1 + d + m->button_count - 1) % (m->button_count - 1) + 1; while (!menuOpen(item));
			sfxPlay(SFX_HIGHLIGHT);
		}
	}
	if (menu == MENU_NEWGAME) {
		if ((down & KEY_A) && askName()) { sfxPlay(SFX_SELECTMENU); openMenu(MENU_MAIN, 1); }
		else if (down & KEY_B) menuGoBack();
		return;
	}
	if (down & KEY_B) { menuGoBack(); return; }
	if (menu == MENU_ERASEDATA) { // both together: it can't be undone
		if ((hidKeysHeld() & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (down & KEY_A)) {
			sfxPlay(SFX_SELECTMENU);
			saveErase();
			musicStop();
			go(SC_INTRO);
		}
		return;
	}
	if (!(down & (KEY_A | KEY_START))) return;
	if (menu == MENU_NAMEENTRY) { if (askName()) sfxPlay(SFX_SELECTMENU); return; }
	const MenuItem *it = menuItem();
	if (!it) return;
	if (!menuOpen(item)) { sfxPlay(SFX_BACK); return; }
	sfxPlay(SFX_SELECTMENU);
	if (m->fall.image >= 0) { moving = 2; nextmenu = it->to; }
	else leadTo(it->to);
}

// showScore(): minutes and seconds, "hours:minutes" when it's given minutes
static const char *showScore(double v) {
	static char s[24];
	int n = (int)floor(v + .5);
	if (n <= 0) return "- -:- -";
	snprintf(s, sizeof s, "%03d:%02d", n / 60, n % 60);
	return s;
}

static void menuFields(void) {
	const Menu *m = &menus[menu];
	const TextField *f = m->fields;
	int n = m->field_count;
	char s[64];
	const MenuItem *it = moving ? NULL : menuItem();
	field(f, n, "description", it ? it->description : "");
	field(f, n, "nextscreen", it ? it->next : "");
	if (menu == MENU_MAIN) {
		snprintf(s, sizeof s, "Welcome %s!", save.name);
		field(f, n, "showname", s);
	}
	field(f, n, "displayname", save.name);
	field(f, n, "special", "");
	if (menu == MENU_SPECIAL) {
		const TextField *sp = screenField(f, n, "special");
		int lines = screenText(sp, save.special, scroll);
		if (scroll > lines - 1) scroll = lines - 1;
	}
	if (menu == MENU_VSRECORDS) {
		const double *r = save.chars[recordchar];
		field(f, n, "charname", record_names[recordchar]);
		for (int i = REC_KOS; i <= REC_TAKEN; i++) {
			char var[16];
			bool percent = i == REC_PLAYPERCENT || i == REC_GIVEN || i == REC_RECOVERED || i == REC_PEAK || i == REC_TAKEN;
			snprintf(var, sizeof var, "s%d", i);
			snprintf(s, sizeof s, percent ? "%.0f%%" : "%.0f", r[i]);
			field(f, n, var, i == REC_TIME ? showScore(r[i] / 60) : s);
		}
		for (int i = 0; i < TILE_COUNT; i++)
			if (!strcmp(tiles[i].id, record_ids[recordchar])) screenPic(&tiles[i].card, 55, 110, 1);
	}
	if (menu == MENU_MISCRECORDS)
		for (int i = 0; i <= MISC_COMPLETE; i++) {
			char var[16];
			snprintf(var, sizeof var, "s%d", i);
			snprintf(s, sizeof s, i == MISC_COMPLETE ? "%.0f%%" : i == MISC_MAPS ? "%.0f/8" : "%.0f", save.misc[i]);
			field(f, n, var, i >= MISC_POWERTIME && i <= MISC_VSTIME ? showScore(save.misc[i] / 60) : s);
		}
}

static void menuTop(void) {
	const Menu *m = &menus[menu];
	screenBackground();
	for (int i = 0; i < (moving ? 1 : m->button_count); i++) if (menuOpen(i)) screenButton(&m->buttons[i], i == item && (i || menu == MENU_NEWGAME));
	if (moving) screenTurned(&m->fall, &m->falls[moving / 2 - 1]);
	menuFields();
}

// each menu's colour in the original: blue alone, red together, yellow, green
static u32 menuColor(int m) {
	switch (m) {
	case MENU_VS: case MENU_LOCAL: case MENU_ONLINE: return COL(175, 11, 20, 255);
	case MENU_OPTIONS: case MENU_NAMEENTRY: case MENU_ERASEDATA: case MENU_ABOUT: return COL(153, 141, 26, 255);
	case MENU_GAMEDATA: case MENU_ARCHIVES: case MENU_MELEERECORDS: case MENU_VSRECORDS: case MENU_MISCRECORDS: case MENU_SPECIAL: return COL(51, 141, 51, 255);
	default: return COL(20, 85, 165, 255);
	}
}
static u32 faded(u32 c, u32 alpha) { return (c & 0xffffff) | alpha << 24; }

// the characters on the bottom screen's pictures: the open ones, in an order that
// changes each time
static int cast[TILE_COUNT], castcount;
static void castShuffle(void) {
	castcount = 0;
	for (int i = 0; i < TILE_COUNT; i++) if (characterOpen(tileChar(i))) cast[castcount++] = tileChar(i);
	for (int i = castcount - 1; i > 0; i--) { int k = rand() % (i + 1), c = cast[i]; cast[i] = cast[k]; cast[k] = c; }
}
static int castChar(int i) { return castcount ? cast[i % castcount] : 0; }

#define ART_TIME 210 // frames before the next ones
// how far off its place a picture still is: it comes in fast and settles
static float artIn(int t, float from) { float k = t < 0 ? 1 : t >= 16 ? 0 : 1 - t / 16.0f; return from * k * k * k; }

// a character in a move, with its shape large behind it and its name
static void artHero(int c, int t, u32 color, float bottom) {
	float s = rosterScale(c, true, 200, bottom - 34, 3);
	rosterShape(c, true, 104 - artIn(t, 260), bottom + 34, ceilf(s) + 2, true, faded(color, 0x60));
	rosterDraw(c, true, 212 + artIn(t, 220), bottom - 2, s, true, 1);
	drawRect(10, bottom - 22, 126 - artIn(t, 126), 19, color);
	label(FONT_TITLE, 16 - artIn(t, 140), bottom - 22, 0, white, "%s", chars[c].name);
}

static void menuArt(Art art, int t, int from, u32 color, float bottom) {
	int turn = from + t / ART_TIME * 4;
	t %= ART_TIME;
	int a = castChar(turn), b = castChar(turn + 1);
	switch (art) {
	case ART_HERO: artHero(a, t, color, bottom); break;
	case ART_DUEL: {
		drawRect(10, bottom - 44, BOT_W - 20, 36, faded(color, 0x70));
		float s = rosterScale(a, false, 130, bottom - 40, 3), r = rosterScale(b, false, 130, bottom - 40, 3);
		if (r < s) s = r;
		rosterDraw(a, false, 78 - artIn(t, 200), bottom - 4, s, true, 1);
		rosterDraw(b, false, 242 + artIn(t, 200), bottom - 4, s, false, 1);
		if (t > 12) label(FONT_BIG, BOT_W / 2, bottom - 44, 2, COL(255, 230, 60, 255), "VS");
		break;
	}
	case ART_FOUR:
		for (int i = 0; i < 4; i++) {
			float x = 12 + i * 74.5f;
			int c = castChar(turn + i);
			drawRect(x, 36, 72, bottom - 36, faded(player_colors[i], 0x90));
			rosterDraw(c, false, x + 36, bottom - 4 + artIn(t - i * 4, 140), rosterScale(c, false, 80, 116, 2), i < 2, 1);
		}
		break;
	case ART_CROWD:
		for (int i = 9; i >= 0; i--) {
			float x = 170 + i % 5 * 30 + i / 5 * 14 + artIn(t, 200), y = bottom - 4 - i / 5 * 34 - (t + i * 7) / 8 % 2 * 2;
			rosterShape(castChar(turn + 1 + i % 3), false, x, y, 1, false, i / 5 ? COL(24, 9, 28, 255) : COL(110, 70, 118, 255));
		}
		rosterDraw(a, true, 84 - artIn(t, 200), bottom - 4, rosterScale(a, true, 170, bottom - 36, 2), true, 1);
		break;
	case ART_ROSTER: {
		int rows = castcount > 14 ? 3 : 2, per = (castcount + rows - 1) / rows;
		for (int i = 0; i < castcount; i++) {
			int row = i / per, n = row == rows - 1 ? castcount - per * (rows - 1) : per;
			float x = BOT_W / 2 + (i % per - (n - 1) / 2.0f) * (280.0f / per), y = bottom - 4 - (rows - 1 - row) * (rows > 2 ? 33 : 56);
			rosterDraw(cast[i], false, x, y, 1, i % per < (per + 1) / 2, 1);
		}
		break;
	}
	case ART_TARGETS: {
		static const float at[3][3] = { {226, 78, 34}, {284, 58, 17}, {280, 124, 20} };
		for (int i = 0; i < 3; i++)
			for (int k = 0; k < 5; k++)
				C2D_DrawCircleSolid(at[i][0] + artIn(t, 160), at[i][1], 0.5f, at[i][2] * (5 - k) / 5, k % 2 ? white : COL(210, 30, 30, 255));
		rosterDraw(a, true, 98 - artIn(t, 200), bottom - 4, rosterScale(a, true, 190, bottom - 36, 2), true, 1);
		break;
	}
	}
}

static void menuBottom(void) {
	static int shownmenu = -1, shownitem, from;
	static unsigned since; // the picture starts again on another button
	if (shownmenu != menu || shownitem != item || scenetime <= 1) {
		if (shownmenu != menu || !castcount) castShuffle();
		shownmenu = menu;
		shownitem = item;
		since = frame;
		from += 5;
	}
	int t = frame - since;
	const MenuItem *it = menuItem();
	const char *title = it ? it->title : "", *about = it ? it->about : "", *keys = "A: choose   B: back";
	Art art = it ? it->art : ART_HERO;
	// a button of the main menu has the colour of where it leads
	u32 color = menuColor(it && menu == MENU_MAIN ? it->to : menu);
	switch (menu) {
	case MENU_NEWGAME: title = "New Game"; about = "Welcome! Enter your name to begin.\nIt can be changed later in the options."; keys = "A: name   B: title"; art = ART_ROSTER; break;
	case MENU_NAMEENTRY: title = "Name Entry"; about = "Your name, as the others see it\nin Local Play and Online Play."; keys = "A: change   B: back"; break;
	case MENU_ERASEDATA: title = "Erase Data"; about = "Hold L and R and press A to erase everything:\nrecords, scores and unlocked fighters.\nIt can't be undone."; keys = "L+R+A   B: back"; art = ART_ROSTER; break;
	case MENU_ABOUT: title = "About"; about = "Super Smash Flash (2006) by McLeodGaming.\nBrought to the 3DS by Renalee5.\nNot affiliated with Nintendo."; keys = "B: back"; break;
	case MENU_VSRECORDS: title = "VS. Records"; about = "Left and Right: another character."; keys = "B: back"; break;
	case MENU_MISCRECORDS: title = "Misc. Records"; about = "Everything counts, whoever you play."; keys = "B: back"; art = ART_ROSTER; break;
	case MENU_SPECIAL: title = "Special"; about = "Up and Down: the rest of the list."; keys = "B: back"; art = ART_ROSTER; break;
	default: break;
	}
	panelGrid();
	if (menu == MENU_VSRECORDS) { // the one whose records are shown
		static int last = -1;
		static unsigned when;
		if (last != recordchar) { last = recordchar; when = frame; }
		int c = 0;
		while (c < CHAR_COUNT - 1 && strcmp(chars[c].id, record_ids[recordchar])) c++;
		artHero(c, frame - when, color, 162);
	} else menuArt(art, t, from, color, 162);
	panelFrame(color, title, keys);
	bool trouble = (menu == MENU_LOCAL || menu == MENU_ONLINE) && netmessage[0];
	panelBox(16, 168, 288, 56);
	label(FONT_BODY, 24, 171, 0, trouble ? COL(255, 210, 90, 255) : white, "%s", trouble ? netmessage : about);
	if (menu == MENU_ABOUT) label(FONT_SMALL, 302, 34, 1, grey, "v%s (%s)", APP_VERSION, BUILD_COMMIT);
}

// --- character select ---

static int tileChar(int i) {
	for (int c = 0; c < CHAR_COUNT; c++) if (!strcmp(chars[c].id, tiles[i].id)) return c;
	return 0;
}

static int tileOf(const char *id) {
	for (int i = 0; i < TILE_COUNT; i++) if (!strcmp(tiles[i].id, id)) return i;
	return 0;
}

// The hand. (The original's select is played with the mouse, its chips dragged.)
// The Circle Pad moves it anywhere, the D-Pad from character to character, both
// in diagonal too; the D-Pad held slides it.
static float handx, handy;
static int padheld;
#define TILE_SIZE 29

static void handTo(int tile) {
	handx = tiles[tile].x + TILE_SIZE / 2;
	handy = tiles[tile].y + TILE_SIZE / 2;
}

// the open character under the hand, or -1
static int handTile(void) {
	for (int i = 0; i < TILE_COUNT; i++) {
		float x = handx - tiles[i].x, y = handy - tiles[i].y;
		if (x >= 0 && x < TILE_SIZE && y >= 0 && y < TILE_SIZE && characterOpen(tileChar(i))) return i;
	}
	return -1;
}

// the nearest character to the hand in a direction (0, 0: any), or -1
static int tileMove(int dx, int dy) {
	float best = 1e9f;
	int to = -1;
	for (int i = 0; i < TILE_COUNT; i++) {
		if (!characterOpen(tileChar(i))) continue;
		float x = tiles[i].x + TILE_SIZE / 2 - handx, y = tiles[i].y + TILE_SIZE / 2 - handy;
		if (dx && x * dx <= 3) continue;
		if (dx && !dy && fabsf(y) > TILE_SIZE / 2) continue;
		if (dy && y * dy <= 10) continue;
		float d = dy ? fabsf(y) * 4 + fabsf(x) : dx ? fabsf(x) : hypotf(x, y);
		if (d < best) { best = d; to = i; }
	}
	return to;
}

static void handMove(u32 down) {
	const u32 pad = KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN;
	u32 held = hidKeysHeld();
	circlePosition c;
	hidCircleRead(&c);
	float vx = 0, vy = 0, push = hypotf(c.dx, c.dy);
	if (push > 24) {
		float v = (push > 150 ? 126 : push - 24) / 126 * 3.6f + .4f;
		vx = c.dx / push * v;
		vy = -c.dy / push * v;
	}
	int dx = (held & KEY_DRIGHT ? 1 : 0) - (held & KEY_DLEFT ? 1 : 0), dy = (held & KEY_DDOWN ? 1 : 0) - (held & KEY_DUP ? 1 : 0);
	padheld = held & pad ? padheld + 1 : 0;
	if (down & pad) {
		int to = tileMove(dx, dy);
		if (to < 0 && handTile() < 0) to = tileMove(0, 0);
		if (to >= 0) handTo(to);
	} else if (padheld > 18) {
		float v = dx && dy ? 2 : 2.8f;
		vx += dx * v;
		vy += dy * v;
	}
	handx = fminf(fmaxf(handx + vx, 4), TOP_W - 6);
	handy = fminf(fmaxf(handy + vy, 4), TOP_H - 8);
}
static bool handOnBack(void) { return handx > 336 && handy < 38; }

// the single player modes' pages: the mode, its record and how it's shown
enum { SHOW_TIME, SHOW_NUMBER, SHOW_NONE };
static const struct { short page, mode, record, show; } modes[] = {
	{PAGE_SELECT_CLASSIC, MODE_CLASSIC, REC_CLASSICMODE, SHOW_NUMBER}, {PAGE_SELECT_ADVENTURE, MODE_ADVENTURE, REC_ADVENTURE, SHOW_NUMBER},
	{PAGE_SELECT_ALLSTAR, MODE_ALLSTAR, REC_ALLSTARMODE, SHOW_NUMBER}, {PAGE_SELECT_TARGETS, MODE_TARGETS, REC_TARGETS, SHOW_TIME},
	{PAGE_SELECT_MAN10, MODE_MAN10, REC_MAN10, SHOW_TIME}, {PAGE_SELECT_MAN100, MODE_MAN100, REC_MAN100, SHOW_TIME},
	{PAGE_SELECT_MINUTE3, MODE_MINUTE3, REC_MINUTE3, SHOW_NUMBER}, {PAGE_SELECT_MINUTE15, MODE_MINUTE15, REC_MINUTE15, SHOW_NUMBER},
	{PAGE_SELECT_CRUEL, MODE_CRUEL, REC_CRUEL, SHOW_NUMBER}, {PAGE_SELECT_BURLY, MODE_BURLY, REC_BURLY, SHOW_NUMBER},
	{PAGE_SELECT_TRAINING, MODE_TRAINING, 0, SHOW_NONE},
};
static int modeOf(int p) {
	for (size_t i = 0; i < sizeof modes / sizeof *modes; i++) if (modes[i].page == p) return i;
	return 0;
}
static bool hasDifficulty(void) { return page == PAGE_SELECT_CLASSIC || page == PAGE_SELECT_ADVENTURE || page == PAGE_SELECT_ALLSTAR; }
static bool hasLives(void) { return page == PAGE_SELECT_CLASSIC || page == PAGE_SELECT_ADVENTURE; }

static int playersOn(void) { return page == PAGE_SELECT_VS ? MAX_PLAYERS : page == PAGE_SELECT_TRAINING ? 2 : 1; }
static bool there(int i) { return i == 0 || (page == PAGE_SELECT_VS ? setup.p[i].exist : i < playersOn()); }
static bool isCpu(int i) { return i > 0 && (page == PAGE_SELECT_TRAINING || setup.p[i].cpu); }

static void useCharacters(void) {
	int cs[MAX_PLAYERS];
	for (int i = 0; i < MAX_PLAYERS; i++) cs[i] = there(i) ? tileChar(cursor[i]) : -1;
	drawUseCharacters(cs, MAX_PLAYERS);
}

// a bank for each player, and one for who it becomes
static void loadVoices(int i) {
	const Fighter *f = &match.f[i];
	const CharStats *st = &chars[f->ch];
	bool becomes = f->exist && st->becomes >= 0;
	fightchar[i] = f->ch;
	sfxLoadBank(i * 2, f->exist ? st->sound : NULL, f->exist ? charGfx(st->id)->extra : NULL);
	sfxLoadBank(i * 2 + 1, becomes ? chars[st->becomes].sound : NULL, becomes ? charGfx(chars[st->becomes].id)->extra : NULL);
}

static void useFighters(void) {
	int cs[MAX_PLAYERS];
	for (int i = 0; i < MAX_PLAYERS; i++) cs[i] = match.f[i].exist ? fightchar[i] : -1;
	drawUseCharacters(cs, MAX_PLAYERS);
}

// the fight "now" says
static void beginFight(const char *music) {
	ssfSeed(netroom ? net.rules.seed : osGetTime() ^ 0x9E3779B9u);
	if (solofight) soloSetup(&now);
	if (inHowto()) now.names = setup.names; // (as they were left: the other modes hide them)
	matchStart(&match, &now);
	if (solofight) soloStarted(&match);
	cameraInit(&camera, &match, netroom ? net.me : 0);
	drawUseStage(now.stage);
	drawUseLevel(now.extra && now.extra->enemy_count, now.targets != NULL, now.hands);
	for (int i = 0; i < MAX_PLAYERS; i++) loadVoices(i);
	useFighters();
	fightphase = now.rule == RULE_WAITING ? 2 : 0;
	phasetime = 0;
	paused = false;
	pausehold = 0;
	winner = -1;
	blow = 0;
	recordsStart(&match, !solofight);
	go(SC_FIGHT);
	if (!fightphase) sfxPlay(inHowto() ? SFX_HOWTO : SFX_READY);
	// the stage's frame script: startmusic.start(0, 999)
	musicVolume(1);
	musicPlay(NULL, music ? music : now.stage->music);
}

static void startHowto(void) {
	solofight = true;
	howtopage = 0;
	soloStart(MODE_HOWTO, tileChar(tileOf("mario")), difficulty, 1);
	beginFight("romfs:/music/howtoplaymusic.ogg");
}

static NetRules netRules(void) {
	NetRules r = {
		.game = setup.game, .timer = setup.timer, .uselives = setup.uselives, .names = setup.names, .stage = stagecursor, .lives = setup.lives,
		.minutes = setup.minutes, .respawn = setup.respawn, .knock = lroundf(setup.knock * 10), .items = lroundf(setup.itemchance * 100),
	};
	return r;
}

static void startFight(void) {
	if (netroom) { // everyone starts it from netStep()
		NetRules r = netRules();
		netStart(&r);
		return;
	}
	solofight = page == PAGE_SELECT_TRAINING;
	if (solofight) {
		solo.foe = tileChar(cursor[1]);
		solo.stage = stagecursor;
		solo.foelevel = 0;
		soloStart(MODE_TRAINING, tileChar(cursor[0]), difficulty, 1);
	} else {
		now = setup;
		now.stage = &stages[stagecursor];
		for (int i = 0; i < MAX_PLAYERS; i++) now.p[i].character = tileChar(cursor[i]);
	}
	beginFight(NULL);
}

// the next player after this one who still has to choose, or MAX_PLAYERS
static int nextToPick(int after) {
	for (int k = 1; k <= MAX_PLAYERS; k++) {
		int i = (after + k) % MAX_PLAYERS;
		if (there(i) && !chosen[i]) return i;
	}
	return MAX_PLAYERS;
}

// the match needs players on two sides
static bool twoSides(void) {
	int side = -1;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		if (!setup.p[i].exist) continue;
		int t = game_teams[setup.game][i];
		if (side >= 0 && t != side) return true;
		side = t;
	}
	return false;
}

static void leaveSelect(void) {
	sfxPlay(SFX_BACK);
	for (size_t i = 0; i < sizeof menu_items / sizeof *menu_items; i++)
		if (menu_items[i].to == GO_PAGE + page) { openMenu(menu_items[i].menu, menu_items[i].item); return; }
}

// whose character the hand holds; it goes back to the one they had
static void pickFor(int p) {
	picking = p;
	hover = 0;
	if (p < MAX_PLAYERS && there(p)) handTo(cursor[p]);
}

static void changeLevel(int p, int d) {
	int l = setup.p[p].level + d;
	if (l < 1 || l > 9) return;
	setup.p[p].level = l;
	sfxPlay(SFX_HIGHLIGHT);
}

// a CPU in a player's place, or nobody
static void changePlayer(int p) {
	setup.p[p].exist = !setup.p[p].exist;
	chosen[p] = false;
	sfxPlay(SFX_HIGHLIGHT);
}

static void changeGame(int d) {
	setup.game = (setup.game + GAME_COUNT + d) % GAME_COUNT;
	sfxPlay(SFX_HIGHLIGHT);
}
static void changeDifficulty(int d) { difficulty = (difficulty + 5 + d) % 5; sfxPlay(SFX_HIGHLIGHT); }
static void changeLives(int d) { sololives = (sololives + 4 + d) % 5 + 1; sfxPlay(SFX_HIGHLIGHT); }

static void selectGo(void) {
	if (page != PAGE_SELECT_VS && page != PAGE_SELECT_TRAINING) {
		sfxPlay(SFX_SELECTMENU);
		musicStop();
		soloStart(modes[modeOf(page)].mode, tileChar(cursor[0]), difficulty, sololives);
		enterStep();
	} else if (page == PAGE_SELECT_TRAINING || twoSides()) { sfxPlay(SFX_SELECTMENU); go(SC_LEVELS); }
	else sfxPlay(SFX_BACK);
}

// The players' boxes on the bottom screen (the original's cards, under its grid).
typedef struct { float x, y, w, h; } Area;
static Area playerBox(int p) {
	if (netroom) return (Area){ 3 + p * 79, 24, 77, 74 };
	if (page == PAGE_SELECT_TRAINING) return (Area){ 40 + p * 124, 8, 116, 168 };
	return (Area){ 3 + p * 79, 4, 77, 168 };
}
#define BOX_HEAD 20
#define LEVEL_ROW 26 // a CPU's level, at the bottom of its box
static const Area game_less = { 3, 176, 28, 26 }, game_more = { 176, 176, 28, 26 }, options_box = { 210, 176, 107, 26 }, go_box = { 96, 205, 128, 32 };
static const Area difficulty_less = { 22, 200, 26, 26 }, difficulty_more = { 146, 200, 26, 26 }, lives_less = { 198, 200, 26, 26 }, lives_more = { 270, 200, 26, 26 };

static touchPosition touch;
static bool touched(Area b) { return touch.px >= b.x && touch.px < b.x + b.w && touch.py >= b.y && touch.py < b.y + b.h; }

// the touch screen has just been touched; true: the page has changed
static bool selectTouch(void) {
	bool vs = page == PAGE_SELECT_VS;
	hidTouchRead(&touch);
	if (hasDifficulty()) {
		if (touched(difficulty_less)) changeDifficulty(-1);
		if (touched(difficulty_more)) changeDifficulty(1);
	}
	if (hasLives()) {
		if (touched(lives_less)) changeLives(-1);
		if (touched(lives_more)) changeLives(1);
	}
	if (playersOn() == 1) return false;
	if (picking == MAX_PLAYERS && touched(go_box)) { selectGo(); return true; }
	if (vs) {
		if (touched(game_less)) changeGame(-1);
		if (touched(game_more)) changeGame(1);
		if (touched(options_box)) { sfxPlay(SFX_SELECTMENU); go(SC_OPTIONS); return true; }
	}
	for (int p = 0; p < playersOn(); p++) {
		Area b = playerBox(p);
		if (!touched(b)) continue;
		if (vs && there(p) && isCpu(p) && touch.py >= b.y + b.h - LEVEL_ROW) changeLevel(p, touch.px < b.x + b.w / 2 ? -1 : 1);
		else if (vs && p && (!there(p) || touch.py < b.y + BOX_HEAD)) {
			changePlayer(p);
			// someone new chooses; without them, whoever hasn't yet
			if (there(p)) pickFor(p);
			else if (picking == p) pickFor(nextToPick(p));
		} else {
			sfxPlay(SFX_HIGHLIGHT);
			chosen[p] = false;
			pickFor(p);
		}
	}
	return false;
}

static void selectUpdate(u32 down) {
	if (netroom) { netSelectUpdate(down); return; }
	menuMusic();
	bool vs = page == PAGE_SELECT_VS;
	if ((down & KEY_TOUCH) && selectTouch()) return;
	handMove(down);
	if (hasDifficulty() && (down & (KEY_L | KEY_R))) changeDifficulty(down & KEY_R ? 1 : -1);
	if (hasLives() && (down & (KEY_X | KEY_Y))) changeLives(down & KEY_X ? 1 : -1);
	if (vs && (down & KEY_SELECT)) { sfxPlay(SFX_SELECTMENU); go(SC_OPTIONS); return; }
	if ((down & KEY_A) && handOnBack()) { leaveSelect(); return; }
	if (vs && (down & KEY_Y)) { // the next player, there or not
		pickFor(picking >= MAX_PLAYERS - 1 ? 0 : picking + 1);
		sfxPlay(SFX_HIGHLIGHT);
	}
	int i = picking;
	if (i == MAX_PLAYERS) {
		if (down & (KEY_START | KEY_A)) { selectGo(); return; }
	} else {
		if (vs && (down & KEY_X) && i > 0) { // a click on the card
			changePlayer(i);
			pickFor(i);
		}
		// "Free For All"...: the original's button, under the header
		if (vs && i == 0 && (down & (KEY_L | KEY_R))) changeGame(down & KEY_R ? 1 : -1);
		if (vs && there(i) && isCpu(i) && (down & (KEY_L | KEY_R))) changeLevel(i, down & KEY_R ? 1 : -1);
		int on = handTile();
		if (there(i) && on >= 0 && on != cursor[i]) { cursor[i] = on; chosen[i] = false; sfxPlay(SFX_HIGHLIGHT); }
		if (down & KEY_START) { // ready, if everyone else has chosen
			if (nextToPick(i) == MAX_PLAYERS || (chosen[i] && nextToPick(i) == i)) pickFor(MAX_PLAYERS);
			else sfxPlay(SFX_BACK);
		} else if ((down & KEY_A) && !there(i)) pickFor(nextToPick(i));
		else if ((down & KEY_A) && on >= 0) {
			sfxPlaySelect(chars[tileChar(on)].voice);
			chosen[i] = true;
			pickFor(nextToPick(i));
		}
	}
	// everyone's sprites, while GO! waits (loading takes a moment)
	if (picking == MAX_PLAYERS && ++hover == 20) useCharacters();
	if (down & KEY_B) {
		int k = picking - 1;
		while (k >= 0 && !there(k)) k--;
		if (k < 0) leaveSelect();
		else { sfxPlay(SFX_BACK); chosen[k] = false; pickFor(k); }
	}
}

// the chip of a player: red, blue, yellow, green (the original has red, blue, and grey for the CPUs)
static void chip(int p, float x, float y) {
	if (p < 2) screenPic(&menu_pics[p ? PIC_CHIP_P2 : PIC_CHIP_P1], x, y, 1);
	else screenPicIn(&menu_pics[PIC_CHIP_CPU], x, y, player_colors[p], .85f);
}

static void selectTop(void) {
	const Page *pg = &pages[page];
	const TextField *f = pg->fields;
	int n = pg->field_count, me = netroom ? net.me : picking;
	bool vs = page == PAGE_SELECT_VS, holding = me < MAX_PLAYERS && there(me) && !(netroom && chosen[me]);
	char s[64];
	screenBackground();
	for (int i = 0; i < TILE_COUNT; i++) if (characterOpen(tileChar(i))) screenPic(&tiles[i].pic, tiles[i].x, tiles[i].y, 1);
	if (playersOn() == 1) { // the original's card; with more players, they're on the bottom screen
		screenPic(&menu_pics[PIC_CARD_P1], pg->cards[0].x, pg->cards[0].y, 1);
		screenPic(&tiles[cursor[0]].card, pg->cards[0].px, pg->cards[0].py, 1);
		field(f, n, "p1name", chars[tileChar(cursor[0])].name);
	} else { // the character in hand, large
		int p = me < MAX_PLAYERS && there(me) ? me : 0, c = tileChar(cursor[p]);
		static int last = -1;
		static unsigned when;
		if (last != c) { last = c; when = frame; }
		int t = frame - when;
		float scale = rosterScale(c, true, 170, 100, 2);
		drawRect(0, 229, 130, 11, PAGE_COLOR); // "*Note: Player 1 is required"
		rosterShape(c, true, 92, 246, rosterScale(c, true, 300, 112, 3), true, COL(30, 13, 34, 255));
		rosterDraw(c, true, 100 - artIn(t, 60), 230, scale, true, 1);
		label(FONT_BIG, 196 + artIn(t, 40), 146, 0, white, "%s", chars[c].name);
		if (netroom) label(FONT_BODY, 197, 184, 0, player_colors[p], "%s", net.players[p].name);
		else if (vs && isCpu(p)) label(FONT_BODY, 197, 184, 0, grey, "Player %d: CPU, level %d", p + 1, setup.p[p].level);
		else label(FONT_BODY, 197, 184, 0, grey, isCpu(p) ? "Player %d: CPU" : "Player %d", p + 1);
	}
	if (vs) {
		field(f, n, "gametype", game_names[setup.game]);
		field(f, n, "meleetype", setup.game == GAME_FFA ? "MELEE (VS)" : "TEAM (VS)");
		if (setup.uselives) snprintf(s, sizeof s, "%d-man survival test!", setup.lives);
		else snprintf(s, sizeof s, "%d minute KO fest!", setup.minutes);
		field(f, n, "matchtype", s);
	} else {
		// the mode's record with this character
		int m = modeOf(page);
		double v = save.chars[recordOf(tileChar(cursor[0]))][modes[m].record];
		snprintf(s, sizeof s, "%.0f", v);
		if (modes[m].show != SHOW_NONE) field(f, n, "scoreshow", modes[m].show == SHOW_TIME ? showScore(v) : v < 0 ? "" : s);
		field(f, n, "matchtype", "Smash all 10 Targets!");
		field(f, n, "difficulty", difficulty_names[difficulty]);
		snprintf(s, sizeof s, "%d", sololives);
		field(f, n, "lives", s);
	}
	if (holding && handTile() >= 0) {
		const Tile *t = &tiles[handTile()];
		drawFrame(t->x - 1, t->y - 1, TILE_SIZE + 2, TILE_SIZE + 2, 2, scenetime / 8 % 2 ? white : player_colors[me]);
	}
	// the chips, on who they've chosen; the one in hand goes with it
	for (int p = playersOn() - 1; p >= 0; p--) {
		if (!there(p) || (p == me && holding) || !(chosen[p] || netroom)) continue;
		if (!chosen[p] && scenetime / 8 % 3 == 2) continue;
		const Tile *t = &tiles[cursor[p]];
		chip(p, t->x + (p % 2 ? 23 : 7), t->y + (p < 2 ? 22 : 8));
	}
	if (vs && picking == MAX_PLAYERS && scenetime / 15 % 2 == 0) screenPic(&menu_pics[PIC_GO_OVER], 571.65f * .6f - 10, 283.9f * .6f, 1);
	if (holding) chip(me, handx + 12, handy + 20);
	if (!netroom || holding) handDraw(handx, handy, player_colors[me < MAX_PLAYERS ? me : 0]);
}

static void optionsLine(float y) {
	char stock[40] = "", clock[40] = "";
	if (setup.uselives) snprintf(stock, sizeof stock, "%d stock%s", setup.lives, setup.lives > 1 ? "s" : "");
	if (setup.timer) snprintf(clock, sizeof clock, "%s%d min", setup.uselives ? ", " : "", setup.minutes);
	label(FONT_BODY, BOT_W / 2, y, 2, grey, "%s, %s%s", game_names[setup.game], stock, clock);
}

static void arrowButton(Area b, const char *sign) { panelButton(b.x, b.y, b.w, b.h, COL(96, 60, 104, 255), sign); }

// a player's box: who they are, their character, and a CPU's level
static void playerCard(int p) {
	Area b = playerBox(p);
	bool on = there(p), cpu = isCpu(p), vs = page == PAGE_SELECT_VS && !netroom, mine = p == (netroom ? net.me : picking);
	bool shown = on && (chosen[p] || mine || netroom);
	u32 color = on ? colorOf(p) : COL(80, 72, 84, 255), high = faded(color, 0xa0), low = faded(color, 0x18);
	int c = tileChar(cursor[p]);
	drawRect(b.x, b.y, b.w, b.h, COL(24, 12, 26, 255));
	C2D_DrawRectangle(b.x, b.y, 0.5f, b.w, b.h, high, high, low, low);
	float foot = b.y + b.h - (vs ? LEVEL_ROW + 18 : 17);
	if (shown) rosterDraw(c, false, b.x + b.w / 2, foot - 2, rosterScale(c, false, b.w + 4, foot - b.y - (netroom ? 18 : BOX_HEAD + 4), 2), p < 2, chosen[p] || mine ? 1 : .5f);
	drawRect(b.x, b.y, b.w, netroom ? 15 : BOX_HEAD, color);
	if (netroom) label(FONT_SMALL, b.x + b.w / 2, b.y + 1, 2, white, "%s", on ? net.players[p].name : "...");
	else label(FONT_BODY, b.x + b.w / 2, b.y + 2, 2, white, "%s", !on ? "Nobody" : cpu ? "CPU" : "Player 1");
	if (!on && vs) {
		label(FONT_BIG, b.x + b.w / 2, b.y + 60, 2, white, "+");
		label(FONT_BODY, b.x + b.w / 2, b.y + 96, 2, grey, "Add a CPU");
	}
	if (on) {
		drawRect(b.x, foot, b.w, 16, COL(0, 0, 0, 200));
		label(FONT_SMALL, b.x + b.w / 2, foot + 2, 2, chosen[p] ? COL(255, 230, 60, 255) : white, "%s", shown ? chars[c].name : "...");
	}
	if (on && vs && cpu) {
		float y = b.y + b.h - LEVEL_ROW;
		arrowButton((Area){ b.x + 1, y, 20, LEVEL_ROW - 1 }, "-");
		arrowButton((Area){ b.x + b.w - 21, y, 20, LEVEL_ROW - 1 }, "+");
		label(FONT_SMALL, b.x + b.w / 2, y + 3, 2, white, "Lvl %d", setup.p[p].level);
		for (int k = 0; k < 9; k++)
			drawRect(b.x + 23 + k * 3.5f, y + 18, 2.5f, 4, k < setup.p[p].level ? COL(255, 230 - k * 22, 40, 255) : COL(70, 50, 74, 255));
	} else if (on && vs) label(FONT_SMALL, b.x + b.w / 2, b.y + b.h - LEVEL_ROW + 6, 2, grey, "%s", save.name);
	drawFrame(b.x, b.y, b.w, b.h, mine ? 2 : 1, mine ? COL(255, 255, scenetime / 10 % 2 ? 160 : 0, 255) : color);
}

static void selectBottom(void) {
	if (netroom) { netSelectBottom(); return; }
	bool vs = page == PAGE_SELECT_VS, ready = picking == MAX_PLAYERS;
	panelGrid();
	if (playersOn() == 1) { // the character, large, and the mode
		const MenuItem *it = NULL;
		for (size_t i = 0; i < sizeof menu_items / sizeof *menu_items; i++) if (menu_items[i].to == GO_PAGE + page) it = &menu_items[i];
		static int last = -1;
		static unsigned when;
		int c = tileChar(cursor[0]);
		bool sets = hasDifficulty();
		u32 color = menuColor(MENU_SINGLEPLAYER);
		if (last != c || scenetime <= 1) { last = c; when = frame; }
		artHero(c, frame - when, color, sets ? 134 : 162);
		panelFrame(color, it ? it->title : "", ready ? "A: go!   B: back" : "A: choose   B: back");
		panelBox(16, sets ? 139 : 168, 288, 56);
		label(FONT_BODY, 24, sets ? 142 : 171, 0, white, "%s", it ? it->about : "");
		if (sets) {
			arrowButton(difficulty_less, "<");
			arrowButton(difficulty_more, ">");
			label(FONT_SMALL, 97, 198, 2, grey, "Difficulty (L/R)");
			label(FONT_BODY, 97, 211, 2, white, "%s", difficulty_names[difficulty]);
		}
		if (hasLives()) {
			arrowButton(lives_less, "<");
			arrowButton(lives_more, ">");
			label(FONT_SMALL, 247, 198, 2, grey, "Lives");
			label(FONT_BODY, 247, 211, 2, white, "%d", sololives);
		}
		return;
	}
	for (int p = 0; p < playersOn(); p++) playerCard(p);
	if (vs) {
		arrowButton(game_less, "<");
		arrowButton(game_more, ">");
		label(FONT_BODY, 104, 180, 2, white, "%s", game_names[setup.game]);
		panelButton(options_box.x, options_box.y, options_box.w, options_box.h, COL(153, 141, 26, 255), "Options");
	}
	if (ready && (!vs || twoSides())) panelButton(go_box.x, go_box.y, go_box.w, go_box.h, scenetime / 15 % 2 ? COL(210, 30, 30, 255) : COL(170, 20, 24, 255), "GO!");
	else if (ready) label(FONT_TITLE, BOT_W / 2, 210, 2, COL(255, 210, 90, 255), "Two teams are needed");
	else if (vs) {
		label(FONT_SMALL, BOT_W / 2, 205, 2, white, "Touch a box to add a CPU, its top to take it away");
		label(FONT_SMALL, BOT_W / 2, 220, 2, grey, picking ? "Y: next player   X: CPU or nobody   L/R: level" : "Y: next player   L/R: teams   SELECT: options");
	} else label(FONT_BODY, BOT_W / 2, 206, 2, grey, "A: choose   B: back");
}

// --- VS options ---

enum { OPT_TIME, OPT_STOCK, OPT_RESPAWN, OPT_KNOCK, OPT_ITEMS, OPT_NAMES, OPT_COUNT };

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// the buttons' steps of _root.itemchance. (The original's text has no word for
// .1 and .35, and keeps the one it had.)
static const float item_chances[6] = { 0, .1f, .15f, .25f, .35f, .5f };
static const char *const item_names[6] = { "Off", "Very Low", "Low", "Medium", "High", "Very High" };
static int itemStep(void) {
	int i = 0;
	while (i < 5 && item_chances[i] < setup.itemchance - .01f) i++;
	return i;
}

static void optionsUpdate(u32 down, u32 held) {
	if (down & (KEY_B | KEY_SELECT | KEY_START)) { sfxPlay(SFX_BACK); go(SC_SELECT); return; }
	int was = option;
	if (down & KEY_UP) option = (option + OPT_COUNT - 1) % OPT_COUNT;
	if (down & KEY_DOWN) option = (option + 1) % OPT_COUNT;
	if (option != was) sfxPlay(SFX_HIGHLIGHT);
	u32 k = repeatKeys(down, held);
	int d = (k & KEY_RIGHT ? 1 : 0) - (k & KEY_LEFT ? 1 : 0);
	bool press = down & (KEY_LEFT | KEY_RIGHT), toggle = down & KEY_A;
	if (!d && !toggle) return;
	switch (option) {
	// one of the two is always on
	case OPT_TIME:
		if (toggle) { setup.timer = !setup.timer; if (!setup.timer) setup.uselives = true; }
		setup.minutes = clampi(setup.minutes + d, 1, 60);
		break;
	case OPT_STOCK:
		if (toggle) { setup.uselives = !setup.uselives; if (!setup.uselives) setup.timer = true; }
		setup.lives = clampi(setup.lives + d, 1, 99);
		break;
	case OPT_RESPAWN: setup.respawn = clampi(setup.respawn + d * 10, 0, 200); break;
	case OPT_KNOCK: setup.knock = clampi((int)roundf(setup.knock * 10) + d, 6, 20) / 10.0f; break;
	case OPT_ITEMS: if (press) setup.itemchance = item_chances[clampi(itemStep() + d, 0, 5)]; break;
	case OPT_NAMES: if (press || toggle) setup.names = !setup.names; break;
	}
	sfxPlay(SFX_HIGHLIGHT);
}

static void optionsTop(void) {
	const Page *pg = &pages[PAGE_VSOPTIONS];
	const TextField *f = pg->fields;
	int n = pg->field_count;
	static const char *const vars[OPT_COUNT] = { "minute", "lives", "healthreset", "knocka", "itemamount", "playnum" };
	char s[24];
	screenBackground();
	const TextField *at = screenField(f, n, vars[option]);
	if (at) drawRect(95, at->y - 1, 212, 16, COL(255, 255, 0, 50));
	snprintf(s, sizeof s, "%d:00", setup.minutes);
	field(f, n, "minute", s);
	snprintf(s, sizeof s, "%d", setup.lives);
	field(f, n, "lives", s);
	snprintf(s, sizeof s, "%d", setup.respawn);
	field(f, n, "healthreset", s);
	snprintf(s, sizeof s, "%.1f", setup.knock);
	field(f, n, "knocka", s);
	field(f, n, "itemamount", item_names[itemStep()]);
	field(f, n, "timeshow", setup.timer ? "On" : "Off");
	field(f, n, "stockshow", setup.uselives ? "On" : "Off");
	field(f, n, "playnum", setup.names ? "On" : "Off");
	bool on[3] = { setup.timer, setup.uselives, setup.names };
	for (int i = 0; i < 3; i++) screenPic(&menu_pics[on[i] ? PIC_SWITCH_ON : PIC_SWITCH_OFF], option_switches[i][0], option_switches[i][1], 1);
}

// everyone who's in the match, side by side
static void playersRow(u32 color, float bottom) {
	int count = 0, k = 0;
	for (int p = 0; p < playersOn(); p++) count += there(p);
	drawRect(10, bottom - 40, BOT_W - 20, 34, faded(color, 0x70));
	for (int p = 0; p < playersOn(); p++) {
		if (!there(p)) continue;
		int c = tileChar(cursor[p]);
		float x = BOT_W / 2 + (k - (count - 1) / 2.0f) * 72;
		rosterDraw(c, false, x, bottom - 4, rosterScale(c, false, 72, bottom - 40, 2), k < (count + 1) / 2, 1);
		k++;
	}
}

static void optionsBottom(void) {
	static const char *const help[OPT_COUNT] = {
		"The match's length. Without lives, the most points win.", "The lives of each player.",
		"The damage players start and come back with.", "How far the hits send.", "How often the items appear.", "The names over the players.",
	};
	u32 color = menuColor(MENU_VS);
	panelGrid();
	playersRow(color, 140);
	optionsLine(146);
	panelFrame(color, "Rules", "A: on/off   B: back");
	panelBox(16, 168, 288, 56);
	label(FONT_BODY, 24, 171, 0, white, "%s\n\nUp and Down: option   Left and Right: change", help[option]);
}

// --- stage select ---

static float buttonX(int i) { return stages[i].btnx * .6f - 10; }
static float buttonY(int i) { return stages[i].btny * .6f; }

static void levelsUpdate(u32 down) {
	menuMusic();
	int dx = (down & KEY_RIGHT ? 1 : 0) - (down & KEY_LEFT ? 1 : 0), dy = (down & KEY_DOWN ? 1 : 0) - (down & KEY_UP ? 1 : 0);
	int to = stagecursor;
	float best = 1e9f;
	for (int i = 0; i < STAGE_COUNT; i++) {
		if (!stageOpen(i)) continue;
		float x = buttonX(i) - buttonX(stagecursor), y = buttonY(i) - buttonY(stagecursor);
		if (dx ? x * dx > 5 && fabsf(y) < 20 : dy && y * dy > 5 && fabsf(x) < 20)
			if (fabsf(x) + fabsf(y) < best) { best = fabsf(x) + fabsf(y); to = i; }
	}
	if (to != stagecursor) { stagecursor = to; sfxPlay(SFX_HIGHLIGHT); }
	if (down & KEY_B) { sfxPlay(SFX_BACK); go(SC_SELECT); if (netroom) netChoosing(false); }
	else if (down & (KEY_A | KEY_START)) startFight();
}

static void levelsTop(void) {
	screenBackground();
	for (int i = 0; i < STAGE_COUNT; i++) {
		if (!stageOpen(i)) continue;
		if (i == stagecursor) drawRect(buttonX(i) - 3, buttonY(i) - 3, 66, 50, COL(255, 255, 0, 255));
		screenPic(&menu_pics[PIC_LEVEL_GREENHILLS + i], buttonX(i), buttonY(i), 1);
	}
	drawTextOutlined(TOP_W / 2, 196, .7f, white, C2D_AlignCenter, "%s", stages[stagecursor].name);
}

static void levelsBottom(void) {
	u32 color = menuColor(page == PAGE_SELECT_VS ? MENU_VS : MENU_SINGLEPLAYER);
	panelGrid();
	playersRow(color, 190);
	panelFrame(color, "Stage", "A: fight   B: back");
	if (page == PAGE_SELECT_VS) optionsLine(204);
}

// --- fight ---

static PadState padFrom(u32 held) {
	PadState p = {
		.up = held & KEY_UP, .down = held & KEY_DOWN, .left = held & KEY_LEFT, .right = held & KEY_RIGHT,
		.control = held & KEY_A, .space = held & (KEY_B | KEY_X | KEY_Y),
	};
	return p;
}

static void soloSounds(void) {
	static const Sfx hands[HSND_COUNT] = { SFX_MASTERSHOOT, SFX_MASTERCRUSH, SFX_MASTERPOKE, SFX_BOMBEXPLODE, SFX_PUNCH1, SFX_MASTERDEAD, SFX_MASTERLAUGH };
	static const struct { unsigned bit; Sfx sfx; } others[] = {
		{1, SFX_SHELLHIT}, {2, SFX_PUNCH2}, {4, SFX_TARGETHIT}, {8, SFX_LIFEGET}, {16, SFX_PUNCH4}, {32, SFX_PUNCH5},
	};
	for (int s = 0; s < HSND_COUNT; s++) if (match.handsounds & 1u << s) sfxPlay(hands[s]);
	for (size_t s = 0; s < sizeof others / sizeof *others; s++) if (match.enemysounds & others[s].bit) sfxPlay(others[s].sfx);
	// Multi-Man's next fighters
	for (int i = 0; i < MAX_PLAYERS; i++) if (match.newplayer & 1 << i) loadVoices(i);
	if (match.newplayer) useFighters();
}

static void fightStep(void) {
	matchStep(&match);
	if (solofight) soloSounds();
	recordsStep(&match);
	if (blow && ++blow >= blowwait) blow = 0;
	cameraUpdate(&camera, &match);
	if (match.beep) sfxPlay(SFX_BEEP);
	for (int s = 0; s < ISND_COUNT; s++) if (match.itemsounds & 1u << s) sfxPlay(SFX_ITEMAPPEAR + s);
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &match.f[i];
		unsigned ev = f->events;
		if (f->punch) sfxPlay(SFX_PUNCH1 + f->punch - 1);
		for (int v = VOICE_JUMP; v <= VOICE_DOWN + 2; v++) // (and its animations' two)
			if (f->voices & 1u << v) sfxPlayBank(i * 2 + (f->ch != fightchar[i]), v);
		if (ev & FEV_CROWD) sfxPlay(SFX_CROWD);
		// the human's "Player 1 defeated", the CPU's "Computer defeated"
		if (ev & FEV_DEFEAT) sfxPlay(f->cpu ? SFX_CPUDEFEAT : SFX_P1DEFEAT);
		if (ev & FEV_DEATH) {
			sfxPlay(SFX_DEATH);
			// blow.gotoAndPlay("left")...: one blast at a time, to the next label
			int side = f->death_side == 'l' ? 0 : f->death_side == 'r' ? 1 : f->death_side == 't' ? 2 : 3;
			blow = blow_labels[side];
			blowwait = side < 3 ? blow_labels[side + 1] : BLOW_FRAMES;
		}
	}
}

#define READY_FRAMES 35 // of the clip's 56

static void leaveFight(void) {
	musicStop();
	musicVolume(1);
	if (inHowto()) { savePercent(); saveWrite(); openMenu(MENU_ARCHIVES, ARCHIVES_HOWTOPLAY); return; }
	go(SC_SELECT);
	picking = MAX_PLAYERS;
}

// the players on the winner's side
static int winnerTeam(int list[MAX_PLAYERS]) {
	int n = 0;
	for (int i = 0; i < MAX_PLAYERS; i++)
		if (winner < WIN_DRAW && sameTeam(&match, i, winner)) list[n++] = i;
	return n;
}

// "done": the crowd, and "The winner is..."; what follows is said after it
static void startResults(void) {
	go(SC_RESULTS);
	phasetime = 0;
	recordsEnd(&match, winner);
	for (int i = 0; i < MAX_PLAYERS; i++) scores[i] = match.f[i].exist ? resultsList(&match, i, (Clear){0}, lists[i], sizeof lists[i]) : 0;
	if (winner == WIN_NOCONTEST) sfxPlay(SFX_NOCONTEST);
	if (winner >= WIN_DRAW) { sfxPlay(SFX_BOO); return; }
	sfxPlay(SFX_CHEER);
	sfxPlay(SFX_WINNERIS);
}

// The character's name, or "team 1", "team 2". As in the original, players 1, 2
// and 4 together, and 3 and 4 against 1 and 2 on their own, aren't named.
static void sayWinner(void) {
	int t[MAX_PLAYERS], n = winnerTeam(t);
	if (n == 1) sfxPlaySelect(chars[fightchar[t[0]]].voice);
	else if (n == 3) { if (match.game != GAME_1V3_3) sfxPlay(SFX_TEAM2); }
	else if (n == 2 && match.game != GAME_1V1V2) sfxPlay(t[0] == 0 ? SFX_TEAM1 : SFX_TEAM2);
}

// --- the single player modes ---

// what's said one after the other: characters' names (chars[]) or sounds
static struct { short character, sfx; } says[6];
static int saycount, saynext, saywait;
static void say(int character, int sfx) {
	says[saycount].character = character;
	says[saycount++].sfx = sfx;
}
static void sayStep(void) {
	if (saynext >= saycount || --saywait > 0) return;
	int sfx = says[saynext].sfx, c = says[saynext++].character;
	if (c >= 0) saywait = sfxPlaySelect(chars[c].voice);
	else { sfxPlay(sfx); saywait = sfxLength(sfx); }
}

static void playOnce(const char *music) {
	char s[48];
	snprintf(s, sizeof s, "romfs:/music/%s.ogg", music);
	musicVolume(1);
	musicPlay(s, NULL);
}

// the page's narrator: "<character>, versus, <the others>"
static void sayLevel(void) {
	int pg = soloPage();
	if (pg == SOLO_CLASSIC6 || pg == SOLO_RACE) { say(-1, SFX_RACE); saywait = 30; return; }
	if (pg == SOLO_CLASSIC7) { say(-1, SFX_MELEE); return; }
	if (pg == SOLO_CLASSIC8) { say(-1, SFX_MASTERLAUGH); return; }
	if (pg == SOLO_CRAZYHAND) { say(-1, SFX_CRAZYLAUGH); return; }
	if (solo.mode != MODE_CLASSIC) return;
	int first = pg == SOLO_CLASSIC2 ? 3 : 2; // (Samus, on your side, isn't named)
	say(solo.character, 0);
	say(-1, SFX_VERSUS);
	for (int i = first; i <= (pg == SOLO_CLASSIC2 ? 4 : 2); i++) if (soloActor(i) >= 0) say(soloActor(i), 0);
}

// the screen of solo.step
static void enterStep(void) {
	saycount = saynext = saywait = 0;
	yes = true;
	solofight = true;
	Step step = solo.step;
	switch (step) {
	case STEP_FIGHT:
		beginFight(soloMusic());
		return;
	case STEP_SELECT:
		musicStop();
		go(SC_SELECT);
		picking = MAX_PLAYERS;
		return;
	case STEP_TITLE:
		musicStop();
		go(SC_TITLE);
		return;
	case STEP_CREDITS:
		go(SC_CREDITS);
		playOnce("finaldestination");
		return;
	default: break;
	}
	go(SC_SOLO);
	int cs[MAX_PLAYERS] = { solo.character, -1, -1, -1 };
	if (step == STEP_PAGE) for (int i = 1; i < MAX_PLAYERS; i++) cs[i] = soloActor(i + 1);
	drawUseCharacters(cs, step == STEP_PAGE || step == STEP_CONTINUE ? MAX_PLAYERS : 0);
	switch (step) {
	case STEP_PAGE: playOnce("classicintro"); sayLevel(); break;
	case STEP_CLEAR: playOnce(rand() % 2 ? "wingame1" : "wingame2"); break;
	case STEP_CONTINUE: playOnce("continuemusic"); sfxPlay(SFX_CONTINUE); break;
	case STEP_ENDING: playOnce("endingmusic"); break;
	case STEP_CONGRATS: musicStop(); sfxPlay(SFX_CONGRATS); break;
	case STEP_CHALLENGER: playOnce("challenger"); break;
	case STEP_UNLOCKED: case STEP_EARNED: playOnce("unlocked"); break;
	default: musicStop(); break;
	}
}

// the fight's over: the records, then what follows
static void endSolo(void) {
	int points = resultsList(&match, 0, soloClear(), lists[0], sizeof lists[0]);
	bool quick = soloShort();
	musicStop();
	if (quick && solo.mode != MODE_TARGETS && match.targetset)
		snprintf(lists[0], sizeof lists[0], "Targets: %d\nTarget Score: %d", match.targetsdown, match.targetsdown * 1000);
	soloEnd(&match, points);
	recordsEnd(&match, WIN_DRAW);
	if (!quick) { enterStep(); return; }
	// "Complete!" or "Failure", and the crowd
	Sfx crowd = solo.success ? SFX_CHEER : SFX_BOO;
	sfxPlay(solo.record ? SFX_NEWRECORD : solo.success ? SFX_COMPLETE : SFX_FAILURE);
	sfxPlay(crowd);
	go(SC_VOICE);
	wait = sfxLength(crowd);
}

static void soloUpdate(u32 down) {
	sayStep();
	bool ok = down & (KEY_A | KEY_START);
	if (down & KEY_DOWN) scroll++;
	if ((down & KEY_UP) && scroll > 0) scroll--;
	if (solo.step == STEP_CONTINUE) {
		if (down & (KEY_LEFT | KEY_RIGHT)) { yes = !yes; sfxPlay(SFX_HIGHLIGHT); }
		if (!ok) return;
		if (yes) sfxPlay(SFX_SELECTMENU);
		else {
			musicStop();
			sfxPlay(SFX_GAMEOVER);
			wait = sfxLength(SFX_GAMEOVER);
			go(SC_GAMEOVER);
			return;
		}
	} else if (solo.step == STEP_ENDING) {
		if (scenetime < 30 || (musicPlaying() && scenetime < 900)) return;
	} else {
		if (!ok) return;
		if (solo.step == STEP_PAGE || solo.step == STEP_CHALLENGER) sfxPlay(SFX_SELECTMENU);
	}
	soloGo(yes);
	enterStep();
}

static void soloTop(void) {
	int pg = soloPage();
	if (pg < 0) return;
	const SoloPage *p = &solo_pages[pg];
	char s[24];
	screenBackground();
	for (int i = 0; i < p->actor_count; i++) {
		int c = soloActor(p->actors[i].who);
		if (c < 0 || !drawHasCharacter(c)) continue;
		// placed as the players' clips are, by their "standing" pose's origin
		const CharGfx *g = charGfx(chars[c].id);
		float k = fabsf(p->actors[i].scale), side = p->actors[i].scale < 0 ? -1 : 1;
		drawCharacter(c, solo.step == STEP_CONTINUE ? POSE_HURT : POSE_STAND, scenetime / 2, true, side > 0,
			p->actors[i].x - g->originx * k * side, p->actors[i].y - g->originy * k, k, false, 100);
	}
	field(p->fields, p->field_count, "p1name", chars[solo.character].name);
	field(p->fields, p->field_count, "_parent.p1name", chars[solo.character].name);
	snprintf(s, sizeof s, "%d", solo.score);
	field(p->fields, p->field_count, "root.totalscore", s);
	const TextField *list = screenField(p->fields, p->field_count, "p1p");
	if (list) {
		int lines = screenText(list, lists[0], scroll), shown = (int)(list->h / list->line);
		if (scroll > lines - shown) scroll = lines > shown ? lines - shown : 0;
	}
	const TextField *won = screenField(p->fields, p->field_count, "unlocktxt");
	if (won && solo.earned) { // on two lines
		TextField two = *won;
		char text[64];
		snprintf(text, sizeof text, "%s", solo.earned);
		char *cut = strstr(text, " been "), *is = strstr(text, " is ");
		if (cut || is) *(cut ? cut : is) = '\n';
		two.h = two.line * 2;
		screenText(&two, text, 0);
	}
	if (solo.step == STEP_CONTINUE) for (int i = 0; i < 2; i++) screenButton(&continue_buttons[i], yes == !i);
}

// one with levels
static bool soloMode(void) { return solo.mode == MODE_CLASSIC || solo.mode == MODE_ADVENTURE || solo.mode == MODE_ALLSTAR; }

static const char *const mode_names[] = {
	[MODE_CLASSIC] = "Classic", [MODE_ADVENTURE] = "Adventure", [MODE_ALLSTAR] = "All-Star", [MODE_TARGETS] = "Target Test", [MODE_MAN10] = "10-Man Melee",
	[MODE_MAN100] = "100-Man Melee", [MODE_MINUTE3] = "3-Minute Melee", [MODE_MINUTE15] = "15-Minute Melee", [MODE_CRUEL] = "Cruel Melee",
	[MODE_BURLY] = "Burly Brawl", [MODE_TRAINING] = "Training", [MODE_HOWTO] = "How to Play" };
static int soloLevels(void) { return solo.mode == MODE_ALLSTAR ? 14 : solo.mode == MODE_CLASSIC ? 8 : 9; }

// between the fights: a picture, where they are, and what to press
static void soloBottom(void) {
	u32 color = menuColor(MENU_SINGLEPLAYER);
	const char *title = mode_names[solo.mode], *keys = "A: go on", *text = "";
	char line[96] = "";
	int t = scenetime, foes[MAX_PLAYERS], n = 0, other = solo.challenger >= 0 ? solo.challenger : solo.character;
	if (soloMode()) snprintf(line, sizeof line, "Lives %d   Score %d   %s", solo.lives, solo.score, difficulty_names[solo.difficulty]);
	panelGrid();
	switch (solo.step) {
	case STEP_PAGE:
		keys = "A: fight";
		for (int i = 2; i <= MAX_PLAYERS; i++) { int c = soloActor(i); if (c >= 0) foes[n++] = c; }
		if (!n) { artHero(solo.character, t, color, 150); break; }
		drawRect(10, 106, BOT_W - 20, 36, faded(color, 0x70));
		rosterDraw(solo.character, false, 66 - artIn(t, 160), 146, rosterScale(solo.character, false, 110, 110, 2), true, 1);
		for (int i = n - 1; i >= 0; i--)
			rosterDraw(foes[i], false, 232 + (i - (n - 1) / 2.0f) * 52 + artIn(t - i * 4, 200), 146, rosterScale(foes[i], false, n > 1 ? 64 : 110, 110, 2), false, 1);
		if (t > 12) label(FONT_BIG, 132, 106, 2, COL(255, 230, 60, 255), "VS");
		break;
	case STEP_CONTINUE:
		title = "Continue?";
		keys = "A: choose";
		text = "Left and Right: go on, or stop here.";
		rosterDraw(solo.character, false, BOT_W / 2, 146, rosterScale(solo.character, false, 200, 110, 2), true, .45f);
		break;
	case STEP_CHALLENGER:
		title = "Warning";
		keys = "A: fight";
		text = "A challenger is approaching!";
		line[0] = 0;
		color = t / 20 % 2 ? COL(175, 11, 20, 255) : COL(120, 8, 14, 255);
		rosterShape(other, false, BOT_W / 2, 148, rosterScale(other, false, 280, 114, 3), false, COL(8, 4, 10, 255));
		break;
	case STEP_UNLOCKED: title = "New fighter"; line[0] = 0; artHero(other, t, color, 150); break;
	case STEP_EARNED: title = "Unlocked"; line[0] = 0; artHero(solo.character, t, color, 150); break;
	case STEP_ENDING: keys = ""; title = "The end"; artHero(solo.character, t, color, 150); break;
	case STEP_CONGRATS: title = "Congratulations"; artHero(solo.character, t, color, 150); break;
	default: text = "Up and Down: the rest of the list."; artHero(solo.character, t, color, 150); break;
	}
	panelFrame(color, title, keys);
	panelBox(16, 154, 288, 72);
	if (solo.earned && (solo.step == STEP_UNLOCKED || solo.step == STEP_EARNED)) text = solo.earned;
	float y = 158;
	if (solo.step == STEP_PAGE && soloMode() && solo.level < soloLevels()) { // the way so far
		int all = soloLevels();
		float w = 272.0f / all;
		label(FONT_TITLE, 24, y - 3, 0, white, "Level %d of %d", solo.level + 1, all);
		for (int i = 0; i < all; i++)
			drawRect(24 + i * w, y + 25, w - 3, 7, i < solo.level ? COL(60, 170, 80, 255) : i == solo.level ? (t / 15 % 2 ? COL(255, 230, 60, 255) : COL(200, 170, 30, 255)) : COL(70, 60, 76, 255));
		y += 40;
	} else if (*text) { label(FONT_BODY, 24, y, 0, white, "%s", text); y += 24; }
	if (*line) label(FONT_BODY, 24, y, 0, grey, "%s", line);
}

// a mode with one fight: what the narrator says
static void voiceBottom(void) {
	u32 color = solo.success ? COL(51, 141, 51, 255) : menuColor(MENU_VS);
	panelGrid();
	artHero(solo.character, scenetime, color, 162);
	panelFrame(color, mode_names[solo.mode], "");
	panelBox(16, 168, 288, 56);
	label(FONT_BIG, BOT_W / 2, 176, 2, COL(255, 230, 60, 255), "%s", solo.record ? "A new record!" : solo.success ? "Complete!" : "Failure");
}

static void gameoverBottom(void) {
	u32 color = COL(96, 20, 30, 255);
	panelGrid();
	rosterShape(solo.character, false, BOT_W / 2, 156, rosterScale(solo.character, false, 280, 122, 3), true, COL(14, 6, 16, 255));
	panelFrame(color, mode_names[solo.mode], "A: go on");
	panelBox(16, 168, 288, 56);
	label(FONT_TITLE, BOT_W / 2, 172, 2, white, "Score %d", solo.score);
	label(FONT_BODY, BOT_W / 2, 200, 2, grey, "Reached level %d of %d", solo.level + 1, soloLevels());
}

static void creditsBottom(void) {
	u32 color = menuColor(MENU_GAMEDATA);
	if (!castcount) castShuffle();
	panelGrid();
	artHero(castChar(scenetime / ART_TIME), scenetime % ART_TIME, color, 226);
	panelFrame(color, "Credits", "START: skip");
}

static void joiningBottom(void) {
	u32 color = menuColor(MENU_ONLINE);
	if (!castcount) castShuffle();
	panelGrid();
	menuArt(ART_DUEL, scenetime, 0, color, 162);
	panelFrame(color, "Join a Room", "B: give up");
	panelBox(16, 168, 288, 56);
	label(FONT_BODY, 24, 171, 0, white, "Calling the host%.*s\nBoth consoles need the same version.", (int)(scenetime / 20 % 4), "...");
}

static void voiceUpdate(void) {
	if (scenetime < wait) return;
	enterStep();
}

// "GAME OVER": the narrator, then its music, then the title
static void gameoverUpdate(u32 down) {
	if (scenetime == wait + 1) playOnce("gameovermusic");
	if ((scenetime > wait + 30 && !musicPlaying()) || scenetime > wait + 600 || (scenetime > 60 && (down & (KEY_A | KEY_START)))) {
		soloGo(false);
		enterStep();
	}
}

static void gameoverTop(void) {
	screenBackground();
	screenPic(&solo_pics[SPIC_GAMEOVER].pic, solo_pics[SPIC_GAMEOVER].x, solo_pics[SPIC_GAMEOVER].y, 1);
}

static void creditsUpdate(u32 down) {
	if (scenetime / 2 < CREDITS_FRAMES && !(down & (KEY_START | KEY_B))) return;
	soloGo(true);
	enterStep();
}

static void creditsTop(void) {
	screenBackground();
	screenCredits(scenetime / 2.0f);
}

// Training's panel: the item, the CPU's attacks, who moves it
static const char *const training_items[ITEM_COUNT] = {
	"Shell", "Bob-omb", "Heart Container", "Maximum Tomato", "Motion- Sensor Bomb", "Saber", "Home-run Bat", "Fan", "Flipper", "Fire Flower",
};
static const struct { short x, y, w, h; } training_buttons[] = { {10, 84, 40, 26}, {270, 84, 40, 26}, {54, 84, 212, 26}, {10, 116, 148, 26}, {162, 116, 148, 26} };

static void trainingUpdate(u32 down) {
	int press = -1;
	if (down & KEY_TOUCH) {
		touchPosition t;
		hidTouchRead(&t);
		for (int i = 0; i < 5; i++)
			if (t.px >= training_buttons[i].x && t.px < training_buttons[i].x + training_buttons[i].w && t.py >= training_buttons[i].y &&
				t.py < training_buttons[i].y + training_buttons[i].h) press = i;
	}
	if (down & KEY_L) press = 0;
	if (down & KEY_R) press = 1;
	if (down & KEY_SELECT) press = 2;
	Fighter *p = &match.f[0], *cpu = &match.f[1];
	if (press == 0) trainitem = (trainitem + ITEM_COUNT - 1) % ITEM_COUNT;
	if (press == 1) trainitem = (trainitem + 1) % ITEM_COUNT;
	if (press == 2) itemCreate(&match, trainitem, fighterX(p), match.stage->y - 300);
	if (press == 3) cpu->level = cpu->level ? 0 : 9;
	if (press == 4) { cpu->cpu = !cpu->cpu; memset(&cpu->pad, 0, sizeof cpu->pad); }
}


// How to Play: L and R (or the touch screen's halves) are the arrows
static void howtoUpdate(u32 down) {
	int d = (down & KEY_R ? 1 : 0) - (down & KEY_L ? 1 : 0);
	if (down & KEY_TOUCH) {
		touchPosition t;
		hidTouchRead(&t);
		d = t.px < BOT_W / 2 ? -1 : 1;
	}
	if (howtopage + d >= 0 && howtopage + d < HOWTO_PAGES) howtopage += d;
}

// the pages are the original's and speak of its keyboard: here, the 3DS's buttons

// a frame of the match: everyone's buttons for it, or a wait
static void netLogic(u32 held) {
	PadState pad = padFrom(held), all[MAX_PLAYERS];
	for (int n = 0; n < 2; n++) {
		while (netPushed() <= netframe + net.delay) {
			int was = netPushed();
			netPush(&pad);
			if (netPushed() == was) break;
		}
		if (!netTake(netframe, all)) { netstall++; return; }
		netstall = 0;
		for (int i = 0; i < MAX_PLAYERS; i++) match.f[i].pad = all[i];
		fightStep();
		netCheck(netframe++, netHash(&match));
		// (late on the others: two at once)
		if (netComplete() - netframe < net.delay + 2 || matchWinner(&match) >= 0) return;
	}
}

static void fightLogic(u32 held) {
	if (netroom) { netLogic(held); return; }
	match.f[0].pad = padFrom(held);
	fightStep();
}

// what a mode shows over the fight
static void soloOver(void) {
	if (solo.mode == MODE_HOWTO) {
		screenHowto(&howto_pages[howtopage]);
		if (howtopage > 0) screenHowto(&howto_arrows[0]);
		if (howtopage < HOWTO_PAGES - 1) screenHowto(&howto_arrows[1]);
		return;
	}
	int count, o = soloCounter(&match, &count);
	char s[16];
	if (solo.mode == MODE_TRAINING) {
		const Overlay *t = &overlays[OVER_TRAINING];
		bool on[2] = { match.f[1].level > 0, false }; // (the second's always off)
		screenFightPic(&t->pic, 0, 0, 1, 1);
		for (int i = 0; i < 2; i++) screenFightPic(&solo_pics[on[i] ? SPIC_TRAINING_ON : SPIC_TRAINING_OFF].pic, t->spots[i].x, t->spots[i].y, 1, 1);
		field(t->fields, t->field_count, "cpucontrol", match.f[1].cpu ? "CPU" : "Human");
		field(t->fields, t->field_count, "onoroff", on[0] ? "On" : "Off");
		field(t->fields, t->field_count, "itemname", training_items[trainitem]);
	}
	if (o < 0) return;
	const Overlay *v = &overlays[o];
	screenFightPic(&v->pic, 0, 0, 1, 1);
	snprintf(s, sizeof s, "%d", count);
	for (int i = 0; i < v->field_count; i++) screenText(&v->fields[i], s, 0);
	if (o != OVER_WAITING) return;
	int next[MAX_PLAYERS - 1], n = soloNext(next);
	for (int i = 0; i < n; i++) {
		const CharGfx *g = charGfx(chars[next[i]].id);
		if (g) drawUi(g->life, v->spots[i].x, v->spots[i].y, hud_players[HUD_WAITING][0].scale, 0, 100);
	}
}

static void fightUpdate(u32 down, u32 held) {
	if (netroom) { // no pause: the others go on
		if (down & KEY_START) { netquit = !netquit; sfxPlay(SFX_HIGHLIGHT); }
		if (netquit && (down & KEY_SELECT)) { netLeaveRoom(NULL); return; }
	} else if ((fightphase == 1 || fightphase == 2) && (down & KEY_START)) {
		paused = !paused;
		sfxPlay(SFX_PAUSE);
		musicVolume(paused ? .3f : 1); // startmusic.setVolume(30) / (100)
	}
	if (paused) {
		if (down & KEY_SELECT) { leaveFight(); return; }
		// the pause held 3 seconds: "No Contest", without "Game!"
		pausehold = held & KEY_START ? pausehold + 1 : 0;
		if (pausehold >= 180) {
			winner = WIN_NOCONTEST;
			musicStop();
			musicVolume(1);
			if (inHowto()) { sfxPlay(SFX_BACK); leaveFight(); }
			else if (solofight) { recordsEnd(&match, winner); sfxPlay(SFX_BACK); leaveFight(); }
			else startResults();
		}
		return;
	}
	phasetime++;
	// "Ready": nobody moves yet (gamestarting), until the clip says "Go"
	if (fightphase == 0) {
		if (phasetime < READY_FRAMES * 2) return;
		fightphase = 1;
		phasetime = 0;
		if (!inHowto()) sfxPlay(SFX_GO);
	}
	if (fightphase == 1 && phasetime >= (56 - READY_FRAMES) * 2) { fightphase = 2; phasetime = 0; }
	if (fightphase == 3) {
		if (phasetime < 150) return;
		if (solofight) endSolo();
		else startResults();
		return;
	}
	// the logic runs every other frame: keys held on either frame count, so a
	// short press isn't lost
	static u32 heldboth;
	heldboth |= held;
	if (frame % 2 == 0) {
		fightLogic(heldboth);
		heldboth = 0;
	}
	if (solofight) {
		if (solo.mode == MODE_TRAINING) trainingUpdate(down);
		if (inHowto()) howtoUpdate(down);
		if (!match.won && !match.lost) return;
		if (solo.waiting) { soloEnd(&match, 0); enterStep(); return; }
		if (soloShort()) { endSolo(); return; }
	}
	winner = solofight ? 0 : matchWinner(&match);
	// "Game!": the frame that says it stops the music
	if (winner >= 0) { fightphase = 3; phasetime = 0; sfxPlay(SFX_GAME); musicStop(); }
}

static void fightTop(void) {
	if (fightphase == 3) return; // "Game!": the stage is gone, the narrator speaks over the empty page
	drawMatch(&match, &camera, frame);
	if (blow) screenFightPic(&blow_pics[blow], blow_at[0], blow_at[1], 2, 1);
	drawMatchHud(&match, solofight ? soloHud() : now.stage - stages);
	if (solofight) soloOver();
	if (fightphase < 2) {
		int t = (fightphase ? READY_FRAMES : 0) + phasetime / 2;
		if (inHowto() && !fightphase) screenHowto(&howto_ready);
		else screenFightPic(&ready_pics[t < 55 ? t : 55], ready_at[0], ready_at[1], 1, 1);
	}
	if (paused) {
		drawRect(0, 0, TOP_W, TOP_H, pause_dim);
		screenFightPic(&pause_pic, 0, 0, 1, 1);
	}
}


// the damage's colour: white, then yellow, orange, red
static u32 damageColor(const Fighter *f) {
	if (f->dead) return COL(120, 112, 124, 255);
	float h = f->health > 150 ? 1 : f->health / 150.0f;
	return h < .5f ? COL(255, 255 - 70 * h, 255 - 400 * h, 255) : COL(255, 220 - 340 * (h - .5f), 55 - 60 * (h - .5f), 255);
}

// a player in the match: who, their damage (it shakes when they're hit), what they have left
static void fighterCard(int i, float x, float y, float w, float h) {
	static int health[MAX_PLAYERS];
	static unsigned hitat[MAX_PLAYERS];
	const Fighter *f = &match.f[i];
	bool tall = h > 100, away = f->dead || (netroom && !netPlaying(i));
	if (f->health > health[i]) hitat[i] = frame;
	health[i] = f->health;
	int since = frame - hitat[i];
	float shake = since < 14 ? (since / 2 % 2 ? 1 : -1) * (14 - since) / 4.0f : 0;
	u32 color = away ? COL(80, 72, 84, 255) : now.game == GAME_FFA ? player_colors[i] : team_colors[game_teams[now.game][i]];
	u32 high = faded(color, 0xa0), low = faded(color, 0x18);
	drawRect(x, y, w, h, COL(24, 12, 26, 255));
	C2D_DrawRectangle(x, y, 0.5f, w, h, high, high, low, low);
	drawRect(x, y, w, 18, color);
	char name[24];
	if (netroom) snprintf(name, sizeof name, "%s", net.players[i].name);
	else if (f->cpu && !solofight) snprintf(name, sizeof name, "CPU, lvl %d", f->level);
	else if (f->cpu || i) snprintf(name, sizeof name, "%s", f->cpu ? "CPU" : "Opponent");
	else snprintf(name, sizeof name, "%s", save.name[0] ? save.name : "Player 1");
	label(FONT_SMALL, x + w / 2, y + 3, 2, white, "%s", name);
	float px = tall ? x + w / 2 : x + w * .28f, foot = tall ? y + 92 : y + h - 4;
	rosterDraw(f->ch, false, px, foot, rosterScale(f->ch, false, tall ? w + 4 : w / 2, foot - y - 21, 2), tall ? i < 2 : i == 0, away ? .3f : 1);
	float dx = tall ? x + w / 2 : x + w * .74f, dy = tall ? y + 91 : y + 17;
	label(FONT_BIG, dx + shake, dy, 2, damageColor(f), "%d%%", f->health);
	dy += 35;
	if (away) label(FONT_BODY, dx, dy - 2, 2, grey, "%s", f->dead ? "Out" : "Has left");
	else if (match.uselives && f->lives <= 5) for (int k = 0; k < f->lives; k++) drawRect(dx - f->lives * 5.5f + k * 11, dy, 9, 9, white), drawRect(dx - f->lives * 5.5f + k * 11 + 1, dy + 1, 7, 7, color);
	else if (match.uselives) label(FONT_SMALL, dx, dy - 2, 2, white, "%d lives", f->lives);
	else if (!solofight) label(FONT_SMALL, dx, dy - 2, 2, white, "%d points", f->points);
	if (tall) label(FONT_SMALL, dx, dy + 13, 2, grey, "KOs %d", f->kills);
}

static void trainingBottom(void) {
	const char *names[5] = { "<", ">", training_items[trainitem], match.f[1].level ? "CPU attacks: on" : "CPU attacks: off", match.f[1].cpu ? "Control: CPU" : "Control: nobody" };
	for (int i = 0; i < 5; i++)
		panelButton(training_buttons[i].x, training_buttons[i].y, training_buttons[i].w, training_buttons[i].h, i == 2 ? COL(153, 141, 26, 255) : COL(96, 60, 104, 255), names[i]);
}

static void howtoBottom(void) {
	static const char *const help[HOWTO_PAGES] = {
		[1] = "D-Pad or Circle Pad: move\nDown: duck",
		[2] = "B, X or Y: jump",
		[3] = "A: attack",
		[5] = "Up + A: air attack upward\nDown + A in the air: air attack downward\nDown + A on the ground: special attack\nA: normal attack\nLeft or Right + A: \"Smash\" attack",
		[6] = "Down: go through a platform",
		[12] = "Here the other players are CPUs.",
		[13] = "Here the other players are CPUs.",
		[14] = "START, then SELECT: quit",
	};
	u32 color = menuColor(MENU_GAMEDATA);
	panelGrid();
	menuArt(ART_HERO, scenetime, howtopage * 3, color, 124);
	panelFrame(color, "How to Play", paused ? "START: resume" : "START: pause");
	panelBox(16, 130, 288, 68);
	if (paused) label(FONT_BODY, BOT_W / 2, 148, 2, COL(255, 230, 60, 255), "Paused\nSTART: resume   SELECT: quit");
	else label(help[howtopage] && strlen(help[howtopage]) > 100 ? FONT_SMALL : FONT_BODY, 24, 133, 0, white, "%s", help[howtopage] ? help[howtopage] : "Read the page on the top screen.");
	panelButton(16, 202, 80, 25, COL(96, 60, 104, 255), "< L");
	panelButton(224, 202, 80, 25, COL(96, 60, 104, 255), "R >");
	label(FONT_TITLE, BOT_W / 2, 203, 2, white, "%d / %d", howtopage + 1, HOWTO_PAGES);
}

static void fightBottom(void) {
	if (inHowto()) { howtoBottom(); return; }
	bool training = solofight && solo.mode == MODE_TRAINING, levels = solofight && soloMode();
	u32 yellow = COL(255, 230, 60, 255);
	int count = 0, k = 0;
	for (int i = 0; i < MAX_PLAYERS; i++) count += match.f[i].exist;
	panelGrid();
	for (int i = 0; i < MAX_PLAYERS; i++) {
		if (!match.f[i].exist) continue;
		if (count == 1) { // alone: large
			const Fighter *f = &match.f[i];
			drawRect(0, 0, 200, 156, faded(player_colors[0], 0x20));
			artHero(f->ch, 100, player_colors[0], 154);
			label(FONT_BIG, 20, 14, 0, damageColor(f), "%d%%", f->health);
			if (match.uselives) label(FONT_BODY, 20, 50, 0, white, "Lives %d", f->lives);
		} else if (training) fighterCard(i, 10 + k * 152, 4, 148, 76);
		else fighterCard(i, BOT_W / 2 - count * 39.5f + 1 + k * 79, 4, 77, 156);
		k++;
	}
	if (training) trainingBottom();
	float y = training ? 150 : 166;
	const char *title = solofight ? mode_names[solo.mode] : match.stage->name;
	panelBox(8, y, 304, 232 - y);
	if (netroom && (netquit || netstall > 15)) {
		label(FONT_TITLE, BOT_W / 2, y + 6, 2, yellow, "%s", netquit ? "Leave the room?" : "Waiting for the others...");
		if (netquit) label(FONT_BODY, BOT_W / 2, y + 36, 2, white, "SELECT: leave   START: stay");
	} else if (paused) {
		label(FONT_TITLE, BOT_W / 2, y + 2, 2, yellow, "Paused");
		label(FONT_BODY, BOT_W / 2, y + 27, 2, white, "START: resume   SELECT: quit");
		label(FONT_SMALL, BOT_W / 2, y + 47, 2, grey, "Hold START for 3 seconds: no contest");
	} else {
		label(FONT_TITLE, 18, y + 2, 0, white, "%s", title);
		if (levels) label(FONT_BODY, 302, y + 5, 1, yellow, "Level %d of %d", solo.level + 1, soloLevels());
		else if (netroom || !solofight) label(FONT_BODY, 302, y + 5, 1, yellow, "%s", game_names[now.game]);
		label(FONT_SMALL, 18, y + 30, 0, grey, "A: attack   B, X, Y: jump   Down + A: special attack");
		label(FONT_SMALL, 18, y + 46, 0, grey, training ? "L, R: item   SELECT: make it   START: pause" : netroom ? "START: leave the room" : "START: pause");
	}
}


// --- results ---

static void resultsUpdate(u32 down) {
	phasetime++;
	if (winner < WIN_DRAW && phasetime == 96) sayWinner(); // once "winneris" is over
	if (down & KEY_DOWN) scroll++;
	if ((down & KEY_UP) && scroll > 0) scroll--;
	if (netroom && (down & (KEY_A | KEY_START | KEY_B))) { sfxPlay(SFX_BACK); netToRoom(NULL); return; }
	if (down & (KEY_A | KEY_START | KEY_B)) { go(SC_SELECT); picking = MAX_PLAYERS; sfxPlay(SFX_BACK); }
}

static void resultsTop(void) {
	const Page *pg = &pages[PAGE_RESULTS];
	const TextField *f = pg->fields;
	int n = pg->field_count, longest = 0;
	// "Player 1", "Players 1 and 3", "Players 2, 3, and 4"
	int t[MAX_PLAYERS], team = winnerTeam(t);
	char s[64], var[24];
	if (winner == WIN_NOCONTEST) snprintf(s, sizeof s, "No Contest");
	else if (winner == WIN_DRAW) snprintf(s, sizeof s, "Draw");
	else if (team == 1) snprintf(s, sizeof s, "Player %d", t[0] + 1);
	else if (team == 2) snprintf(s, sizeof s, "Players %d and %d", t[0] + 1, t[1] + 1);
	else snprintf(s, sizeof s, "Players %d, %d, and %d", t[0] + 1, t[1] + 1, t[2] + 1);
	screenBackground();
	field(f, n, "winner", s);
	for (int i = 0; i < MAX_PLAYERS; i++) {
		if (!match.f[i].exist) continue;
		for (int k = 0; k < TILE_COUNT; k++)
			if (!strcmp(tiles[k].id, chars[fightchar[i]].id)) screenPic(&tiles[k].card, pg->cards[i].px, pg->cards[i].py, 1);
		snprintf(var, sizeof var, "root.p%dpoints", i + 1);
		snprintf(s, sizeof s, "%d", match.f[i].points);
		field(f, n, var, s);
		snprintf(var, sizeof var, "p%dpoints", i + 1);
		snprintf(s, sizeof s, "%d", scores[i]);
		field(f, n, var, s);
		snprintf(var, sizeof var, "p%dp", i + 1);
		int lines = screenText(screenField(f, n, var), lists[i], scroll);
		if (lines > longest) longest = lines;
	}
	if (scroll > longest - 5) scroll = longest > 5 ? longest - 5 : 0;
}

static void resultsBottom(void) {
	int t[MAX_PLAYERS], team = winner >= 0 ? winnerTeam(t) : 0;
	u32 color = menuColor(MENU_VS);
	panelGrid();
	if (team) artHero(fightchar[t[scenetime / ART_TIME % team]], scenetime % ART_TIME, colorOf(t[scenetime / ART_TIME % team]), 118);
	else playersRow(color, 118);
	panelFrame(color, team > 1 ? "The winners" : team ? "The winner" : winner == WIN_NOCONTEST ? "No contest" : "Draw", "A: go on");
	panelBox(16, 122, 288, 105);
	static const char *const columns[4] = { "KOs", "Falls", "SDs", "Score" };
	static const short at[4] = { 174, 210, 244, 296 };
	for (int c = 0; c < 4; c++) label(FONT_SMALL, at[c], 124, 1, grey, "%s", columns[c]);
	label(FONT_SMALL, 24, 124, 0, grey, "Up, Down: the lists");
	int row = 0;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &match.f[i];
		if (!f->exist) continue;
		float y = 140 + row++ * 21;
		int v[4] = { f->kills, f->deaths, f->suicides, scores[i] };
		drawRect(20, y, 280, 19, faded(colorOf(i), 0x60));
		drawRect(20, y, 4, 19, colorOf(i));
		label(FONT_BODY, 30, y, 0, white, "%s", chars[fightchar[i]].name);
		for (int c = 0; c < 4; c++) label(FONT_BODY, at[c], y, 1, white, "%d", v[c]);
	}
}

// the background of what's on the screen, and the sheets it needs
static void useScreens(void) {
	int bg = -1;
	switch (scene) {
	case SC_TITLE: bg = pages[PAGE_TITLE].bg; break;
	case SC_ROOMS: case SC_JOINING:
	case SC_MENU: bg = menus[menu].bg; break;
	case SC_SELECT: bg = pages[page].bg; break;
	case SC_OPTIONS: bg = pages[PAGE_VSOPTIONS].bg; break;
	case SC_LEVELS: bg = pages[PAGE_LEVELS].bg; break;
	case SC_RESULTS: bg = pages[PAGE_RESULTS].bg; break;
	case SC_SOLO: if (soloPage() >= 0) bg = solo_pages[soloPage()].bg; break;
	case SC_GAMEOVER: case SC_CREDITS: bg = solo_pages[SOLO_EMPTY].bg; break;
	default: break;
	}
	// the menus' pictures leave room for the fight's
	screenUse(bg, scene != SC_FIGHT, scene == SC_FIGHT);
	if (scene == SC_MENU || scene == SC_TITLE) { drawUseCharacters(NULL, 0); }
	screenUseCredits(scene == SC_CREDITS);
	screenUseHowto(scene == SC_FIGHT && inHowto());
	if (scene != SC_FIGHT) { drawUseStage(NULL); drawUseLevel(false, false, 0); }
}

// --- with other consoles ---

static MatchSetup ownsetup; // VS's options and cursors, kept for after
static int owncursor[MAX_PLAYERS];

static int tileOfChar(int c) {
	for (int i = 0; i < TILE_COUNT; i++) if (tileChar(i) == c) return i;
	return 0;
}

// the room's page: VS's character select, everyone choosing at once
static void netEnterRoom(void) {
	ownsetup = setup;
	memcpy(owncursor, cursor, sizeof cursor);
	page = PAGE_SELECT_VS;
	memset(chosen, 0, sizeof chosen);
	for (int i = 0; i < MAX_PLAYERS; i++) setup.p[i].cpu = false;
	cursor[net.me] = owncursor[0];
	if (!characterOpen(tileChar(cursor[net.me]))) cursor[net.me] = tileOf("mario");
	netmatch = net.match;
	picking = net.me;
	handTo(cursor[net.me]);
	netSays(NULL);
	go(SC_SELECT);
	sfxPlay(SFX_CHOOSE);
}

static void netBegin(bool ok, int m) {
	if (ok) netroom = m == MENU_LOCAL ? NET_LOCAL : NET_ONLINE;
	else { openMenu(m, 1); netSays(net.error); sfxPlay(SFX_BACK); }
}

static void netLeaveRoom(const char *why) {
	bool inroom = scene != SC_JOINING;
	int m = netroom == NET_LOCAL ? MENU_LOCAL : MENU_ONLINE;
	if (scene == SC_FIGHT) { musicStop(); musicVolume(1); recordsEnd(&match, WIN_DRAW); }
	netLeave();
	netroom = NET_OFF;
	aptSetSleepAllowed(true);
	if (inroom) { setup = ownsetup; owncursor[0] = cursor[net.me]; memcpy(cursor, owncursor, sizeof cursor); }
	sfxPlay(SFX_BACK);
	openMenu(m, 1);
	netSays(why);
}

// after a match, or when it can't go on
static void netToRoom(const char *why) {
	if (scene == SC_FIGHT) { musicStop(); musicVolume(1); recordsEnd(&match, WIN_DRAW); }
	netRoom();
	chosen[net.me] = false;
	picking = net.me;
	netSays(why);
	go(SC_SELECT);
}

#define ADDRESS_FILE "sdmc:/3ds/ssf_3ds/address.txt"
// the friend's address (the last one is kept), then the code
static bool askAddress(char address[24], int *code) {
	SwkbdState kb;
	char last[24] = "", digits[8] = "";
	FILE *f = fopen(ADDRESS_FILE, "r");
	if (f) { if (!fgets(last, sizeof last, f)) last[0] = 0; fclose(f); }
	last[strspn(last, "0123456789.")] = 0;
	swkbdInit(&kb, SWKBD_TYPE_NUMPAD, 2, 15);
	swkbdSetNumpadKeys(&kb, L'.', 0);
	swkbdSetHintText(&kb, "Your friend's address, like 81.2.69.142");
	swkbdSetInitialText(&kb, last);
	if (swkbdInputText(&kb, address, 24) != SWKBD_BUTTON_RIGHT) return false;
	swkbdInit(&kb, SWKBD_TYPE_NUMPAD, 2, 4);
	swkbdSetHintText(&kb, "The room's code: 4 digits");
	if (swkbdInputText(&kb, digits, sizeof digits) != SWKBD_BUTTON_RIGHT) return false;
	*code = atoi(digits);
	f = fopen(ADDRESS_FILE, "w");
	if (f) { fputs(address, f); fclose(f); }
	return true;
}

static void netChoice(int to) {
	char address[24];
	int code;
	netSays(NULL);
	switch (to) {
	case GO_HOSTLOCAL:
	case GO_HOSTONLINE:
		netBegin(netHost(to == GO_HOSTLOCAL ? NET_LOCAL : NET_ONLINE, save.name), to == GO_HOSTLOCAL ? MENU_LOCAL : MENU_ONLINE);
		if (netroom) { aptSetSleepAllowed(false); netEnterRoom(); }
		break;
	case GO_JOINLOCAL:
		item = 0;
		if (netLook()) go(SC_ROOMS);
		else netBegin(false, MENU_LOCAL);
		break;
	case GO_JOINONLINE:
		if (!askAddress(address, &code)) { openMenu(MENU_ONLINE, ONLINE_JOIN); break; }
		netBegin(netJoin(address, code, save.name), MENU_ONLINE);
		if (netroom) { aptSetSleepAllowed(false); go(SC_JOINING); }
		break;
	}
}

// every frame, whatever the page
static void netStep(void) {
	if (!netroom) return;
	if (net.host) { NetRules r = netRules(); if (net.phase == NET_LOBBY) net.rules = r; }
	netUpdate();
	if (net.kind == NET_OFF) { netLeaveRoom(net.error); return; }
	if (scene == SC_JOINING) {
		if (net.phase == NET_JOINING) return;
		netEnterRoom();
	}
	if (net.phase == NET_FIGHT && net.match != netmatch) {
		if (scene == SC_FIGHT) return; // (the last one first)
		netmatch = net.match;
		netframe = netstall = 0;
		netquit = solofight = false;
		now = setup;
		now.game = net.rules.game;
		now.timer = net.rules.timer;
		now.uselives = net.rules.uselives;
		now.names = net.rules.names;
		now.lives = net.rules.lives;
		now.minutes = net.rules.minutes;
		now.respawn = net.rules.respawn;
		now.knock = net.rules.knock / 10.0f;
		now.itemchance = net.rules.items / 100.0f;
		now.stage = &stages[net.rules.stage];
		for (int i = 0; i < MAX_PLAYERS; i++) {
			now.p[i].exist = net.players[i].present;
			now.p[i].cpu = false;
			now.p[i].character = net.players[i].character;
		}
		beginFight(NULL);
		return;
	}
	if (scene == SC_FIGHT) {
		if (net.outofstep) netToRoom("The consoles don't agree any more.");
		else if (netCount() < 2 && fightphase < 3) netToRoom("Everyone else has left.");
		else if (net.phase == NET_LOBBY && fightphase < 3) netToRoom(NULL);
		return;
	}
	// what the page shows is the room's
	for (int i = 0; i < MAX_PLAYERS; i++) {
		setup.p[i].exist = net.players[i].present;
		if (i == net.me) continue;
		cursor[i] = tileOfChar(net.players[i].character);
		chosen[i] = net.players[i].present && net.players[i].ready;
	}
	if (net.host) return;
	setup.game = net.rules.game;
	setup.timer = net.rules.timer;
	setup.uselives = net.rules.uselives;
	setup.lives = net.rules.lives;
	setup.minutes = net.rules.minutes;
}

static bool netReady(void) {
	for (int i = 0; i < MAX_PLAYERS; i++) if (net.players[i].present && !chosen[i]) return false;
	return netCount() >= 2 && twoSides();
}

static void netSelectUpdate(u32 down) {
	menuMusic();
	int me = net.me, *c = &cursor[me], was = *c;
	if (net.host && (down & KEY_SELECT)) { sfxPlay(SFX_SELECTMENU); go(SC_OPTIONS); return; }
	if (net.host && (down & (KEY_L | KEY_R))) changeGame(down & KEY_R ? 1 : -1);
	if (!chosen[me]) {
		handMove(down);
		int on = handTile();
		if (on >= 0) *c = on;
		if (*c != was) sfxPlay(SFX_HIGHLIGHT);
		if ((down & KEY_A) && handOnBack()) { netLeaveRoom(NULL); return; }
		if ((down & KEY_A) && on >= 0) { sfxPlaySelect(chars[tileChar(*c)].voice); chosen[me] = true; }
		else if (down & KEY_B) { netLeaveRoom(NULL); return; }
	} else if (down & KEY_B) { sfxPlay(SFX_BACK); chosen[me] = false; }
	else if (net.host && (down & (KEY_A | KEY_START))) {
		if (netReady()) { sfxPlay(SFX_SELECTMENU); netChoosing(true); go(SC_LEVELS); }
		else sfxPlay(SFX_BACK);
	}
	picking = chosen[me] ? net.host && netReady() ? MAX_PLAYERS : MAX_PLAYERS + 1 : me;
	netPick(tileChar(*c), chosen[me]);
}

static void netSelectBottom(void) {
	const char *what = !chosen[net.me] ? "Choose your character" : netCount() < 2 ? "Waiting for the others to come in" : !twoSides() ? "Two teams are needed" :
		!netReady() ? "Waiting for everyone to choose" : net.host ? "A: go!" : net.choosing ? "The host is choosing the stage" : "Waiting for the host";
	panelGrid();
	label(FONT_TITLE, BOT_W / 2, 2, 2, white, "%s", what);
	for (int p = 0; p < MAX_PLAYERS; p++) playerCard(p);
	optionsLine(103);
	panelBox(8, 122, 304, 78);
	u32 yellow = COL(255, 230, 60, 255);
	if (netmessage[0]) label(FONT_BODY, 16, 126, 0, COL(255, 210, 90, 255), "%s", netmessage);
	else if (netroom == NET_ONLINE && net.host) {
		label(FONT_BIG, 304, 124, 1, yellow, "%04d", net.code);
		label(FONT_SMALL, 304, 156, 1, grey, "the room's code");
		label(FONT_SMALL, 16, 124, 0, grey, "On the same Wi-Fi:");
		label(FONT_BODY, 16, 136, 0, white, "%s", net.address);
		if (net.outside[0]) {
			label(FONT_SMALL, 16, 153, 0, grey, "From the internet:");
			label(FONT_BODY, 16, 165, 0, white, "%s", net.outside);
		}
		if (net.open < 0) label(FONT_SMALL, 16, 183, 0, grey, "Internet: asking your router to let the others in...");
		else if (net.open) label(FONT_SMALL, 16, 183, 0, COL(110, 220, 130, 255), "Internet: ready (%d of %d ports open)", net.open, NET_DOORS);
		else label(FONT_SMALL, 16, 183, 0, COL(255, 210, 90, 255), net.outside[0] ? "Internet: your router said no. Open UDP port %d on it" : "Internet: your router doesn't answer (UDP port %d)", NET_PORT);
	} else label(FONT_BODY, 16, 126, 0, white, netroom == NET_LOCAL && net.host ? "Your room is in the list of the consoles around you." : "The host chooses the rules and the stage.");
	label(FONT_SMALL, BOT_W / 2, 206, 2, white, chosen[net.me] ? net.host ? "A: go!   B: change" : "B: change" : "A: choose   B: leave");
	if (net.host) label(FONT_SMALL, BOT_W / 2, 221, 2, grey, "L/R: teams   SELECT: options");
}

// the rooms around
static int rooms;
static void roomsUpdate(u32 down) {
	if (scenetime % 90 == 5) rooms = netLookStep(); // (it takes about a second)
	if (scenetime == 1) rooms = 0;
	if (item >= rooms) item = rooms ? rooms - 1 : 0;
	if ((down & KEY_DOWN) && item < rooms - 1) { item++; sfxPlay(SFX_HIGHLIGHT); }
	if ((down & KEY_UP) && item > 0) { item--; sfxPlay(SFX_HIGHLIGHT); }
	if (down & KEY_B) { netLeave(); sfxPlay(SFX_BACK); openMenu(MENU_LOCAL, LOCAL_JOIN); }
	else if ((down & KEY_A) && rooms) {
		sfxPlay(SFX_SELECTMENU);
		netBegin(netEnter(item, save.name), MENU_LOCAL);
		if (netroom) { aptSetSleepAllowed(false); go(SC_JOINING); }
	}
}

static void roomsTop(void) {
	screenBackground();
	if (!rooms) drawText(34, 70, .6f, white, 0, "Looking for rooms%.*s", scenetime / 20 % 4, "...");
	for (int i = 0; i < rooms; i++) {
		if (i == item) drawRect(28, 58 + i * 17, 200, 17, COL(255, 255, 0, 70));
		drawText(34, 58 + i * 17, .5f, white, 0, "%s's room", net_rooms[i].name);
		drawText(222, 58 + i * 17, .5f, white, C2D_AlignRight, "%d/%d", net_rooms[i].players, MAX_PLAYERS);
	}
}

static void roomsBottom(void) {
	panelGrid();
	menuArt(ART_DUEL, scenetime, 0, menuColor(MENU_LOCAL), 162);
	panelFrame(menuColor(MENU_LOCAL), "Join a Room", rooms ? "A: enter   B: back" : "B: back");
	panelBox(16, 168, 288, 56);
	label(FONT_BODY, 24, 171, 0, white, "%s", rooms ? "Up and Down: another room." : "The others have to create a room, in\nVS. Mode, Local Play.");
}

static void joiningTop(void) {
	screenBackground();
	drawText(34, 70, .6f, white, 0, "Joining%.*s", scenetime / 20 % 4, "...");
}

int main(void) {
	osSetSpeedupEnable(true);
	romfsInit();
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	drawInit();
	screenInit();
	rosterInit();
	sfxInit();
	musicInit();
	srand(osGetTime());
	saveLoad();
	savePercent();
	cursor[0] = tileOf("mario");
	cursor[1] = tileOf("pikachu");
	cursor[2] = tileOf("link");
	cursor[3] = tileOf("kirby");

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown(), held = hidKeysHeld();
		frame++;
		scenetime++;
		save.misc[MISC_POWERTIME] += 1 / 60.0;
		netStep();
		switch (scene) {
		case SC_INTRO: introUpdate(down); break;
		case SC_TITLE: titleUpdate(down); break;
		case SC_MENU: menuUpdate(down); break;
		case SC_SELECT: selectUpdate(down); break;
		case SC_OPTIONS: optionsUpdate(down, held); break;
		case SC_LEVELS: levelsUpdate(down); break;
		case SC_FIGHT: fightUpdate(down, held); break;
		case SC_RESULTS: resultsUpdate(down); break;
		case SC_SOLO: soloUpdate(down); break;
		case SC_VOICE: voiceUpdate(); break;
		case SC_GAMEOVER: gameoverUpdate(down); break;
		case SC_CREDITS: creditsUpdate(down); break;
		case SC_ROOMS: roomsUpdate(down); break;
		case SC_JOINING: if (down & KEY_B) netLeaveRoom(NULL); break;
		}
		useScreens();

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		drawBeginFrame();
		screenBeginFrame();
		C2D_TargetClear(top, PAGE_COLOR);
		C2D_SceneBegin(top);
		switch (scene) {
		case SC_INTRO: introTop(); break;
		case SC_TITLE: titleTop(); break;
		case SC_MENU: menuTop(); break;
		case SC_SELECT: selectTop(); break;
		case SC_OPTIONS: optionsTop(); break;
		case SC_LEVELS: levelsTop(); break;
		case SC_FIGHT: fightTop(); break;
		case SC_RESULTS: resultsTop(); break;
		case SC_SOLO: soloTop(); break;
		case SC_VOICE: break; // the empty page
		case SC_GAMEOVER: gameoverTop(); break;
		case SC_CREDITS: creditsTop(); break;
		case SC_ROOMS: roomsTop(); break;
		case SC_JOINING: joiningTop(); break;
		}
		C2D_TargetClear(bottom, COL(16, 16, 28, 255));
		C2D_SceneBegin(bottom);
		switch (scene) {
		case SC_INTRO: drawRect(0, 0, BOT_W, BOT_H, 0xff000000); break; // all black
		case SC_TITLE: titleBottom(); break;
		case SC_MENU: menuBottom(); break;
		case SC_SELECT: selectBottom(); break;
		case SC_OPTIONS: optionsBottom(); break;
		case SC_LEVELS: levelsBottom(); break;
		case SC_FIGHT: fightBottom(); break;
		case SC_RESULTS: resultsBottom(); break;
		case SC_SOLO: soloBottom(); break;
		case SC_VOICE: voiceBottom(); break;
		case SC_ROOMS: roomsBottom(); break;
		case SC_JOINING: joiningBottom(); break;
		case SC_GAMEOVER: gameoverBottom(); break;
		case SC_CREDITS: creditsBottom(); break;
		}
		C3D_FrameEnd(0);
	}

	saveWrite();
	musicExit();
	sfxExit();
	screenExit();
	rosterExit();
	drawExit();
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	romfsExit();
	return 0;
}
