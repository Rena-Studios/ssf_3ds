#include <math.h>
#include <stdio.h>
#include <string.h>
#include "hud.h"
#include "item.h"
#include "screen_ids.h"
#include "solo.h"

Solo solo;

const char *const difficulty_names[5] = { "Very Easy", "Easy", "Normal", "Hard", "Very Hard" };

static int byId(const char *id) {
	for (int i = 0; i < CHAR_COUNT; i++) if (!strcmp(chars[i].id, id)) return i;
	return 0;
}

static bool unlocked(const char *id) { return save.chars[recordOf(byId(id))][REC_OPEN]; }
// Math.round(Math.random() * n)
static int randomOf(int n) { return (int)floorf(ssfRandom() * n + .5f); }

// --- the levels of Classic and Adventure ---

typedef enum {
	L_ARENA, // a VS stage
	L_LEVEL, // a level of its own
	L_TARGETS, L_HANDS,
} Kind;
typedef struct {
	Kind kind;
	short stage;       // stages[] or levels[]
	short page, done;  // solo_pages[] (-1: none)
	GameType game;
	int minutes;
	float items;
	const char *music; // NULL: the stage's
} SoloLevel;

static const SoloLevel classic[] = {
	{L_ARENA, STAGE_GREENHILLS, SOLO_CLASSIC1, SOLO_DONE_CLASSIC1, GAME_FFA, 5, .25f, NULL},
	{L_ARENA, STAGE_SUBCON, SOLO_CLASSIC2, SOLO_DONE_CLASSIC2, GAME_2V2_12, 5, .25f, "mariosong"},
	{L_TARGETS, LEVEL_TARGETS, -1, SOLO_DONE_TARGETS, GAME_FFA, 2, 0, NULL},
	{L_ARENA, STAGE_HYRULE, SOLO_CLASSIC4, SOLO_DONE_CLASSIC4, GAME_FFA, 5, .25f, "temple"},
	{L_ARENA, STAGE_WHISPY, SOLO_CLASSIC5, SOLO_DONE_CLASSIC5, GAME_1V3_1, 5, .25f, "kirbysong"},
	{L_LEVEL, LEVEL_RACE2, SOLO_CLASSIC6, SOLO_DONE_CLASSIC6, GAME_FFA, 1, 0, NULL},
	{L_ARENA, STAGE_BATTLEFIELD, SOLO_CLASSIC7, SOLO_DONE_CLASSIC7, GAME_1V3_1, 5, .25f, "menu2"},
	{L_HANDS, STAGE_FD, SOLO_CLASSIC8, SOLO_DONE_CLASSIC8, GAME_FFA, 5, 0, NULL},
};
static const SoloLevel adventure[] = {
	{L_LEVEL, LEVEL_SMW, SOLO_SMW, SOLO_DONE_SMW, GAME_FFA, 5, .25f, NULL},
	{L_ARENA, STAGE_PEACH, SOLO_CASTLE, SOLO_DONE_CASTLE, GAME_1V3_1, 5, .5f, "mariosong"},
	{L_LEVEL, LEVEL_ISLAND, SOLO_ISLAND, SOLO_DONE_ISLAND, GAME_1V3_1, 5, 0, NULL},
	{L_TARGETS, LEVEL_TARGETS, -1, SOLO_DONE_TARGETS, GAME_FFA, 2, 0, NULL},
	{L_ARENA, STAGE_STADIUM, SOLO_STADIUM, SOLO_DONE_STADIUM, GAME_1V3_1, 5, .5f, "pokemonsong"},
	{L_ARENA, STAGE_STADIUM, -1, SOLO_DONE_STADIUM2, GAME_1V3_1, 5, .5f, "pokemonsong"},
	{L_LEVEL, LEVEL_RACE1, SOLO_RACE, SOLO_DONE_RACE, GAME_FFA, 1, 0, NULL},
	{L_ARENA, STAGE_HYRULE, SOLO_HYRULE, SOLO_DONE_HYRULE, GAME_1V3_1, 5, .25f, "temple"},
	{L_HANDS, STAGE_FD, SOLO_CRAZYHAND, SOLO_DONE_CRAZYHAND, GAME_FFA, 5, 0, NULL},
};
enum { CLASSIC_SAMUS = 1, CLASSIC_LINK = 3, CLASSIC_KIRBYS, CLASSIC_RACE, CLASSIC_CROWD, CLASSIC_LEVELS = 8 };
enum { ADV_CASTLE = 1, ADV_STADIUM = 4, ADV_STADIUM2, ADV_RACE, ADV_HYRULE, ADV_LEVELS = 9 };

static bool sequence(void) { return solo.mode == MODE_CLASSIC || solo.mode == MODE_ADVENTURE; }
static const SoloLevel *level(void) { return solo.mode == MODE_CLASSIC ? &classic[solo.level] : &adventure[solo.level]; }

// "playerN.healthdivision": player 1's and the others', by difficulty
static float division(int player) {
	static const float ones[5] = { 18, 16, 14, 12, 18 }, others[5] = { 10, 12, 14, 16, 18 };
	if (player) return others[solo.difficulty];
	return solo.mode == MODE_ALLSTAR ? 18 : ones[solo.difficulty];
}
// their attackrange, jumprange, chanceattack... are those of these levels
static int cpuLevel(void) {
	static const int levels_[5] = { 1, 4, 6, 7, 9 };
	return levels_[solo.difficulty];
}

// who's there is drawn when the level's page is reached: the page shows them
static struct { int count, who[MAX_PLAYERS - 1]; } foes;

static void drawFoes(void) {
	foes.count = 0;
	if (sequence() && level()->kind != L_ARENA) return;
	if (solo.mode == MODE_CLASSIC) {
		int r;
		switch (solo.level) {
		case 0:
			r = randomOf(4) + 1;
			foes.count = 1;
			foes.who[0] = byId(r == 1 ? "tails" : r == 3 ? "knuckles" : r == 4 && unlocked("shadow") ? "shadow" :
				r == 5 && unlocked("supersonic") ? "supersonic" : "sonic");
			break;
		case CLASSIC_SAMUS: // Samus is on player 1's side
			foes.who[0] = byId("samus");
			foes.who[1] = byId("mario");
			foes.who[2] = byId("luigi");
			foes.count = unlocked("luigi") ? 3 : 2;
			break;
		case CLASSIC_LINK:
			r = randomOf(2) + 1;
			foes.count = 1;
			foes.who[0] = byId(r == 1 ? "zelda" : r == 3 && unlocked("younglink") ? "younglink" : "link");
			break;
		case CLASSIC_KIRBYS:
			foes.count = 3;
			for (int i = 0; i < 3; i++) foes.who[i] = byId("kirby");
			break;
		default: break; // the crowd: soloSetup()
		}
	} else if (solo.mode == MODE_ADVENTURE) {
		bool mewtwo = unlocked("mewtwo"), jigglypuff = unlocked("jigglypuff");
		switch (solo.level) {
		case ADV_CASTLE:
			foes.count = 2;
			foes.who[0] = foes.who[1] = byId("mario");
			break;
		case ADV_STADIUM:
			foes.count = 3;
			foes.who[0] = byId("pikachu");
			foes.who[1] = byId(mewtwo ? "mewtwo" : "pikachu");
			foes.who[2] = byId(jigglypuff ? "jigglypuff" : "pikachu");
			break;
		case ADV_STADIUM2:
			foes.count = 1;
			foes.who[0] = byId(mewtwo ? "mewtwo" : jigglypuff ? "jigglypuff" : "pikachu");
			break;
		default: // Hyrule
			foes.who[0] = byId("zelda");
			foes.who[1] = byId("link");
			foes.who[2] = byId("younglink");
			foes.count = unlocked("younglink") ? 3 : 2;
			break;
		}
	}
}

// --- All-Star ---

#define ALLSTAR_LEVELS 14
static int allstarFoes(void) { return solo.level < 4 ? 1 : solo.level < 8 ? 2 : 3; } // btype

int soloNext(int list[MAX_PLAYERS - 1]) {
	int n = allstarFoes();
	bool last = solo.level == ALLSTAR_LEVELS - 1; // Mr. Game & Watch, three times
	for (int i = 0; i < n; i++) list[i] = byId(crowd_ids[solo.order[last ? 27 : solo.arrnum - n + i] - 1]);
	return last ? 1 : n;
}

static void waitingRoom(void) {
	solo.waiting = true;
	solo.step = STEP_FIGHT;
	if (solo.level < ALLSTAR_LEVELS - 1) solo.arrnum += allstarFoes();
}

// --- the steps ---

static void enterLevel(void) {
	if (solo.mode == MODE_ALLSTAR) { waitingRoom(); return; }
	drawFoes();
	solo.step = sequence() && level()->page >= 0 ? STEP_PAGE : STEP_FIGHT;
}

void soloStart(Mode mode, int character, int difficulty, int lives) {
	int foe = solo.foe, foelevel = solo.foelevel, stage = solo.stage;
	memset(&solo, 0, sizeof solo);
	solo.foe = foe;
	solo.foelevel = foelevel;
	solo.stage = stage;
	solo.mode = mode;
	solo.character = character;
	solo.difficulty = difficulty;
	solo.initiallives = solo.lives = mode == MODE_CLASSIC || mode == MODE_ADVENTURE ? lives : 1;
	solo.challenger = -1;
	solo.hearts = 3;
	if (mode == MODE_ALLSTAR) {
		// everyone once, Mr. Game & Watch (17) the last
		for (int i = 0; i < 28; i++) solo.order[i] = i + 1;
		for (int i = 27; i > 0; i--) {
			int k = (int)(ssfRandom() * (i + 1)), t = solo.order[i];
			solo.order[i] = solo.order[k];
			solo.order[k] = t;
		}
		for (int i = 0; i < 27; i++) if (solo.order[i] == 17) { solo.order[i] = solo.order[27]; solo.order[27] = 17; }
	}
	enterLevel();
}

int soloPage(void) {
	switch (solo.step) {
	case STEP_PAGE: return level()->page;
	case STEP_CLEAR: return solo.mode == MODE_ALLSTAR ? SOLO_DONE_ALLSTAR : level()->done;
	case STEP_BONUS: return SOLO_DONE_TARGETS;
	case STEP_CONTINUE: return SOLO_CONTINUE;
	case STEP_ENDING: case STEP_CREDITS: return SOLO_EMPTY;
	case STEP_CONGRATS: return SOLO_CONGRATS;
	case STEP_CHALLENGER: return SOLO_CHALLENGER;
	case STEP_UNLOCKED: return SOLO_UNLOCKED;
	case STEP_EARNED: return SOLO_EARNED;
	default: return -1;
	}
}

int soloActor(int who) { return who == 1 ? solo.character : who - 2 < foes.count ? foes.who[who - 2] : -1; }

static Stage arena; // a VS stage with a mode's own differences

static void foe(MatchSetup *s, int i, int character, int lvl) {
	s->p[i].exist = s->p[i].cpu = true;
	s->p[i].character = character;
	s->p[i].level = lvl;
	s->p[i].lives = 1;
	s->p[i].healthdivision = division(i);
}

static void crowdOf(MatchSetup *s, int n, bool classicone) {
	// the first three from the list, kept among the first 13 characters
	int list = n ? n : 11;
	for (int i = 0; i < list; i++) s->queue[i] = randomOf(27) + 1;
	s->crowd = n;
	s->rule = RULE_CROWD;
	s->crowdstats = true;
	s->noneutral = true;
	for (int i = 1; i < MAX_PLAYERS; i++) {
		int c = crowdFirst(s->queue[i - 1], classicone);
		foe(s, i, c < 0 ? byId("kirby") : c, cpuLevel()); // (it keeps the last level's)
	}
}

static const TargetSet *targetSet(void) {
	const char *id = record_ids[recordOf(solo.character)]; // (Sheik's are Zelda's)
	for (int i = 0; i < TARGET_SETS; i++) if (!strcmp(target_sets[i].id, id)) return &target_sets[i];
	return &target_sets[0];
}

// Battlefield isn't placed as in VS on the page
static void onePlayer(Stage *s) {
	s->pagex = 37.8f;
	s->pagey = 25.3f;
	s->pagescale = .899f;
	s->pagescaley = .82f;
}

static void useLevel(MatchSetup *s, int n) {
	s->extra = &levels[n];
	s->stage = &levels[n].stage;
	s->p[0].scale = levels[n].playerscale;
}

void soloSetup(MatchSetup *s) {
	memset(s, 0, sizeof *s);
	s->uselives = true;
	s->knock = 1;
	s->game = GAME_FFA;
	s->difficulty = solo.difficulty;
	s->p[0].exist = true;
	s->p[0].character = solo.character;
	s->p[0].lives = solo.lives;
	s->p[0].healthdivision = division(0);
	for (int i = 0; i < 28; i++) if (i < 13 || unlocked(crowd_ids[i])) s->unlocked |= 1u << i;
	if (solo.challenger >= 0) {
		// two minutes on Final Destination, a life each, against the best CPU
		s->stage = &stages[STAGE_FD];
		s->rule = RULE_KO;
		s->timer = true;
		s->minutes = 2;
		s->itemchance = .25f;
		s->p[0].lives = 1;
		foe(s, 1, solo.challenger, 9);
		if (solo.mode != MODE_CLASSIC && solo.mode != MODE_ADVENTURE) s->p[0].healthdivision = s->p[1].healthdivision = 14;
		if (sequence()) s->p[0].newone = 30;
		return;
	}
	s->timer = true;
	if (sequence()) {
		const SoloLevel *l = level();
		s->game = l->game;
		s->minutes = l->minutes;
		s->itemchance = l->items;
		s->p[0].newone = 30;
		s->overrange = solo.mode == MODE_ADVENTURE;
		if (l->kind == L_LEVEL) {
			useLevel(s, l->stage);
			s->rule = RULE_GOAL;
		} else if (l->kind == L_TARGETS) {
			useLevel(s, l->stage);
			s->uselives = false;
			s->rule = RULE_TARGETS;
			s->targets = targetSet();
		} else if (l->kind == L_HANDS) {
			s->stage = &stages[l->stage];
			s->rule = RULE_HANDS;
			s->hands = solo.mode == MODE_ADVENTURE ? 2 : 1;
		} else {
			arena = stages[l->stage];
			s->stage = &arena;
			s->rule = RULE_KO;
			for (int i = 0; i < foes.count; i++) foe(s, i + 1, foes.who[i], cpuLevel());
			if (solo.mode == MODE_CLASSIC) {
				if (solo.level == 0) arena.topbounds = 600;
				if (solo.level == CLASSIC_SAMUS) {
					arena.leftbounds = arena.rightbounds = 600;
					s->names = true;
				}
				if (solo.level == CLASSIC_KIRBYS)
					for (int i = 1; i < MAX_PLAYERS; i++) {
						s->p[i].lives = 5;
						s->p[i].level = 1;
						s->p[i].knock = 2;
						s->p[i].healthdivision = 2 + solo.difficulty;
					}
				if (solo.level == CLASSIC_CROWD) {
					crowdOf(s, 12, true);
					for (int i = 1; i < MAX_PLAYERS; i++) s->p[i].knock = 4;
				}
			} else {
				if (solo.level == ADV_CASTLE) s->rule = RULE_KO_SLOW;
				if (solo.level == ADV_STADIUM) arena.starty[1] = 226;
				if (solo.level == ADV_STADIUM2) { // a giant
					arena.starty[1] = -37.4f;
					s->p[1].scale = 4;
					s->p[1].newone = 120;
				}
				if (solo.level == ADV_HYRULE) {
					s->p[1].lives = 2;
					for (int i = 1; i < MAX_PLAYERS; i++) s->p[i].healthdivision = 14;
				}
			}
		}
		if (l->stage == STAGE_BATTLEFIELD && l->kind == L_ARENA) onePlayer(&arena);
		return;
	}
	if (solo.mode == MODE_ALLSTAR) {
		s->respawn = 0;
		if (solo.waiting) {
			useLevel(s, LEVEL_WAITING);
			s->rule = RULE_WAITING;
			s->timer = false;
			s->keephealth = true;
			return;
		}
		int list[MAX_PLAYERS - 1], n = allstarFoes();
		soloNext(list);
		s->stage = &stages[STAGE_FD];
		s->rule = RULE_KO;
		s->game = GAME_1V3_1;
		s->minutes = 5;
		s->itemchance = .25f;
		for (int i = 0; i < n; i++) {
			foe(s, i + 1, list[i], cpuLevel());
			if (solo.level == ALLSTAR_LEVELS - 1) { s->p[i + 1].lives = 8; s->p[i + 1].knock = 4; }
		}
		return;
	}
	if (solo.mode == MODE_TARGETS) {
		useLevel(s, LEVEL_TARGETS);
		s->uselives = false;
		s->countup = true;
		s->rule = RULE_TARGETS;
		s->targets = targetSet();
		return;
	}
	if (solo.mode == MODE_HOWTO) {
		s->stage = &stages[STAGE_FD];
		s->uselives = false;
		s->timer = false;
		s->rule = RULE_HOWTO;
		s->p[0].healthdivision = 0;
		foe(s, 1, byId("link"), 0); // the second keyboard player's
		s->p[1].cpu = false;
		s->p[1].healthdivision = 0;
		return;
	}
	if (solo.mode == MODE_TRAINING) {
		s->stage = &stages[solo.stage];
		s->uselives = false;
		s->timer = false;
		s->rule = RULE_TRAINING;
		s->game = GAME_1V3_1;
		s->p[0].healthdivision = 0;
		foe(s, 1, solo.foe, 0);
		s->p[1].healthdivision = 0;
		return;
	}
	// Multi-Man Melee
	static const struct { int count, minutes; float knock, one, others, items; } rules[] = { // from MODE_MAN10
		{10, 0, 4, 24, 14, .5f}, {100, 0, 5, 24, 12, .5f}, {0, 3, 6, 24, 12, .5f}, {0, 15, 5, 24, 12, .5f}, {0, 0, .25f, 8, 30, 0}, {0, 0, 1, 24, 12, .5f},
	};
	int k = solo.mode - MODE_MAN10;
	arena = stages[STAGE_BATTLEFIELD];
	onePlayer(&arena);
	s->stage = &arena;
	s->game = GAME_1V3_1;
	crowdOf(s, rules[k].count, false);
	s->minutes = rules[k].minutes;
	s->countup = k < 2;
	s->timer = k < 4;
	s->itemchance = rules[k].items;
	s->p[0].healthdivision = rules[k].one;
	// (written "knocback" the second time in the original: only the sides change)
	if (solo.mode == MODE_MAN100) s->p[0].knock = .5f;
	if (solo.mode == MODE_CRUEL) s->p[0].knock = 3;
	if (solo.mode == MODE_BURLY) {
		// one character, drawn once, against you
		int n = randomOf(27) + 1;
		if (n > 13 && !(s->unlocked >> (n - 1) & 1)) { n -= 15; if (n <= 0) n = randomOf(12) + 1; }
		for (int i = 0; i <= 10; i++) s->queue[i] = n;
		s->crowdstats = false;
		for (int i = 1; i < MAX_PLAYERS; i++) s->p[i].character = byId(crowd_ids[n - 1]);
	}
	for (int i = 1; i < MAX_PLAYERS; i++) {
		s->p[i].knock = rules[k].knock;
		s->p[i].healthdivision = rules[k].others;
		s->p[i].level = 6; // attackrange 80, chanceattack .5
	}
}

void soloStarted(Match *m) {
	Fighter *p = &m->f[0];
	if (solo.challenger >= 0) return;
	if (solo.mode == MODE_MAN100 || solo.mode == MODE_CRUEL) p->knockup = 1;
	if (solo.mode != MODE_ALLSTAR) return;
	p->health = solo.health;
	if (!solo.waiting) return;
	static const float at[3] = { 20, 100, 180 };
	for (int i = 0; i < solo.hearts; i++) itemCreate(m, ITEM_HEART, m->stage->x + at[i], m->stage->y - 200);
}

bool soloShort(void) {
	if (solo.challenger >= 0) return false;
	return sequence() ? level()->kind == L_TARGETS : solo.mode != MODE_ALLSTAR;
}

int soloHud(void) {
	if (solo.challenger >= 0) return STAGE_FD;
	if (solo.mode == MODE_ALLSTAR) return solo.waiting ? HUD_WAITING : STAGE_FD;
	if (solo.mode == MODE_TARGETS) return HUD_TARGETS;
	if (solo.mode == MODE_TRAINING) return solo.stage;
	if (solo.mode == MODE_HOWTO) return STAGE_FD;
	if (!sequence()) return HUD_MULTIMAN;
	const SoloLevel *l = level();
	if (l->kind == L_TARGETS) return HUD_TARGETS;
	if (l->kind == L_LEVEL) return HUD_LEVEL;
	return l->stage == STAGE_BATTLEFIELD ? HUD_MULTIMAN : l->stage;
}

const char *soloMusic(void) {
	static char s[48];
	const char *name = NULL;
	if (solo.challenger < 0 && sequence()) name = level()->music;
	else if (solo.challenger < 0 && solo.mode >= MODE_MAN10 && solo.mode <= MODE_BURLY) name = solo.mode == MODE_BURLY ? "burlybrawl" : "menu2";
	if (!name) return NULL;
	snprintf(s, sizeof s, "romfs:/music/%s.ogg", name);
	return s;
}

int soloCounter(const Match *m, int *count) {
	*count = 0;
	if (solo.challenger >= 0) return -1;
	if (solo.mode == MODE_ALLSTAR && solo.waiting) {
		*count = solo.level == ALLSTAR_LEVELS - 1 ? 1 : 28 - solo.arrnum + allstarFoes();
		return OVER_WAITING;
	}
	if (m->rule != RULE_CROWD) return -1;
	if (!m->crowd) { *count = m->f[0].kills; return OVER_KOS; }
	*count = m->crowd - m->crowdnext;
	for (int i = 1; i < MAX_PLAYERS; i++) *count += !m->f[i].dead;
	return OVER_REMAINING;
}

Clear soloClear(void) {
	Clear c = {
		.level = sequence() || solo.mode == MODE_ALLSTAR,
		.mode = solo.mode == MODE_CLASSIC && solo.level == CLASSIC_LEVELS - 1 ? 1 : solo.mode == MODE_ADVENTURE && solo.level == ADV_LEVELS - 1 ? 2 : 0,
	};
	c.veryhard = solo.difficulty == 4 && (c.mode || (solo.mode == MODE_ALLSTAR && solo.level == ALLSTAR_LEVELS - 1));
	return c;
}

// what a mode's end brings: a challenger, then a stage or a mode, then the credits
static void afterwards(void) {
	solo.challenger = challengerAfter(solo.won, solo.character, solo.lost, solo.lives == solo.initiallives, solo.difficulty);
	if (solo.challenger >= 0) { solo.step = STEP_CHALLENGER; return; }
	if (solo.won != WON_CLASSIC && solo.won != WON_ADVENTURE) { solo.step = STEP_SELECT; return; }
	solo.earned = earningsAfter(false);
	solo.step = solo.earned ? STEP_EARNED : STEP_CREDITS;
}

// a time or a number of KOs, if it's the best with this character
static void keepRecord(int record, double v, bool less) {
	double *r = &save.chars[recordOf(solo.character)][record];
	solo.record = *r < 0 || (less ? v < *r : v > *r);
	if (solo.record) *r = v;
}

void soloEnd(const Match *m, int points) {
	bool won = m->won;
	solo.record = false;
	solo.success = won;
	if (solo.challenger >= 0) {
		if (won) {
			static char text[48];
			int r = recordOf(solo.challenger);
			save.chars[r][REC_OPEN] = 1;
			snprintf(text, sizeof text, "%s has been unlocked!", unlockName(solo.challenger));
			solo.earned = text;
			saveNote(text);
			solo.step = STEP_UNLOCKED;
		} else {
			solo.challenger = -1;
			solo.step = sequence() ? STEP_CREDITS : solo.mode == MODE_TARGETS ? STEP_SELECT : STEP_TITLE;
		}
		return;
	}
	if (solo.mode == MODE_ALLSTAR && solo.waiting) {
		solo.health = m->f[0].health;
		int left = 0; // the hearts still there
		for (int i = 0; i < solo.hearts; i++) left += m->items[i].on && !m->items[i].pickedup;
		solo.hearts = left;
		solo.waiting = false;
		solo.step = STEP_FIGHT;
		return;
	}
	if (solo.mode == MODE_ALLSTAR) solo.health = m->f[0].health;
	if (sequence() && level()->kind == L_TARGETS) {
		solo.score += m->targetsdown * 1000;
		solo.step = STEP_BONUS;
		if (!m->targetsdown) soloGo(true);
		return;
	}
	if (sequence() || solo.mode == MODE_ALLSTAR) {
		solo.lives = m->f[0].lives;
		if (won) { solo.score += points; solo.step = STEP_CLEAR; return; }
		if (solo.lives > 0) solo.lives--; // out of time
		if (solo.lives <= 0) solo.step = STEP_CONTINUE;
		else enterLevel();
		return;
	}
	// the ones with a record: then a challenger, or the character select
	solo.step = STEP_SELECT;
	if (solo.mode == MODE_TRAINING || solo.mode == MODE_HOWTO) return;
	if (solo.mode == MODE_CRUEL || solo.mode == MODE_BURLY) solo.success = won = m->f[0].kills > 0;
	if (won) {
		if (solo.mode == MODE_TARGETS) keepRecord(REC_TARGETS, m->totalseconds, true);
		if (solo.mode == MODE_MAN10) keepRecord(REC_MAN10, m->totalseconds, true);
		if (solo.mode == MODE_MAN100) keepRecord(REC_MAN100, m->totalseconds, true);
		if (solo.mode == MODE_MINUTE3) keepRecord(REC_MINUTE3, m->f[0].kills, false);
		if (solo.mode == MODE_MINUTE15) keepRecord(REC_MINUTE15, m->f[0].kills, false);
		if (solo.mode == MODE_CRUEL) keepRecord(REC_CRUEL, m->f[0].kills, false);
		if (solo.mode == MODE_BURLY) keepRecord(REC_BURLY, m->f[0].kills, false);
	}
	solo.won = solo.mode == MODE_TARGETS ? WON_TARGETS : solo.mode == MODE_MAN100 ? WON_MAN100 : WON_MINUTE3;
	if (solo.mode == MODE_TARGETS || (won && (solo.mode == MODE_MAN100 || solo.mode == MODE_MINUTE3))) afterwards();
}

void soloGo(bool yes) {
	switch (solo.step) {
	case STEP_PAGE: solo.step = STEP_FIGHT; break;
	case STEP_CLEAR:
	case STEP_BONUS:
		solo.level++;
		if (solo.level < (solo.mode == MODE_CLASSIC ? CLASSIC_LEVELS : solo.mode == MODE_ADVENTURE ? ADV_LEVELS : ALLSTAR_LEVELS)) enterLevel();
		else solo.step = STEP_ENDING;
		break;
	case STEP_CONTINUE:
		if (!yes) { solo.step = STEP_TITLE; break; }
		solo.lost = true;
		solo.lives = solo.initiallives;
		solo.score = (int)floorf(solo.score / 2.0f + .5f);
		if (solo.mode == MODE_ALLSTAR) {
			if (solo.level < ALLSTAR_LEVELS - 1) { solo.arrnum -= allstarFoes(); solo.hearts = 3; }
		}
		enterLevel();
		break;
	case STEP_ENDING: solo.step = STEP_CONGRATS; break;
	case STEP_CONGRATS: {
		int record = solo.mode == MODE_CLASSIC ? REC_CLASSICMODE : solo.mode == MODE_ADVENTURE ? REC_ADVENTURE : REC_ALLSTARMODE;
		double *r = &save.chars[recordOf(solo.character)][record];
		if (solo.score > *r) *r = solo.score;
		if (solo.mode == MODE_ALLSTAR) {
			solo.earned = earningsAfter(true);
			solo.step = solo.earned ? STEP_EARNED : STEP_CREDITS;
		} else {
			solo.won = solo.mode == MODE_CLASSIC ? WON_CLASSIC : WON_ADVENTURE;
			afterwards();
		}
		savePercent();
		saveWrite();
		break;
	}
	case STEP_CHALLENGER: solo.step = STEP_FIGHT; break;
	case STEP_UNLOCKED: // someone else may be next
		if (solo.mode == MODE_MAN100 || solo.mode == MODE_MINUTE3 || solo.mode == MODE_TARGETS) { solo.challenger = -1; solo.step = STEP_SELECT; }
		else afterwards();
		break;
	case STEP_EARNED:
		solo.earned = solo.mode == MODE_ALLSTAR ? NULL : earningsAfter(false);
		if (!solo.earned) solo.step = STEP_CREDITS;
		savePercent();
		saveWrite();
		break;
	case STEP_CREDITS: solo.step = STEP_TITLE; break;
	default: break;
	}
}
