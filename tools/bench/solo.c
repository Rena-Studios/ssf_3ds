// solo: every single player mode with the CPU in player 1's place, from the
// first page to the credits: the fights end on their own or, when they're lost or
// last too long, as if they had been won one time out of two.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "screen_ids.h"
#include "solo.h"

static int fights, own, problems, pagesseen, unlocks, continues;
static bool seen[SOLO_COUNT];

static void bad(const char *what) {
	printf("problem: mode %d level %d: %s\n", solo.mode, solo.level, what);
	problems++;
}

static void fight(void) {
	static Match m;
	MatchSetup s;
	char list[1024];
	int count, t, limit = 30 * 60 * 6;
	soloSetup(&s);
	s.p[0].cpu = true;
	s.p[0].level = 9;
	matchStart(&m, &s);
	soloStarted(&m);
	recordsStart(&m, false);
	if (soloHud() < 0) bad("no meters");
	int hearts = solo.hearts, waiting = solo.waiting;
	for (t = 0; t < limit && !m.won && !m.lost; t++) {
		matchStep(&m);
		recordsStep(&m);
		for (int i = 0; i < MAX_PLAYERS; i++) {
			const Fighter *f = &m.f[i];
			if (f->exist && (!isfinite(f->x) || !isfinite(f->y) || f->ch < 0 || f->ch >= CHAR_COUNT)) { bad("a player is nowhere"); return; }
			if (m.uselives && f->lives < 0) { bad("negative lives"); return; }
		}
		soloCounter(&m, &count);
		if (count < 0) { bad("a negative counter"); return; }
		if (s.rule == RULE_WAITING && t > 300) break; // the CPU doesn't look for the door
		if (s.rule == RULE_TRAINING && t > 3000) break;
	}
	fights++;
	own += t < limit && (m.won || m.lost);
	if (!m.won && rand() % 2) { m.won = true; m.lost = false; if (m.f[0].lives < 1) m.f[0].lives = 1; }
	if (!m.won) m.lost = true;
	if (waiting) { m.won = true; m.lost = false; }
	if (m.targetset && !m.targetsdown) m.targetsdown = rand() % 9;
	int points = resultsList(&m, 0, soloClear(), list, sizeof list);
	soloEnd(&m, points);
	if (waiting && (solo.hearts > hearts || solo.hearts < 0)) bad("hearts");
	recordsEnd(&m, WIN_DRAW);
}

int main(void) {
	saveLoad();
	saveErase();
	srand(1);
	for (int run = 0; run < 40; run++)
		for (int mode = MODE_CLASSIC; mode <= MODE_TRAINING; mode++) {
			ssfSeed(run * 100 + mode + 1);
			int c;
			do c = rand() % CHAR_COUNT; while (!characterOpen(c) || !strcmp(chars[c].id, "sheik") || !strcmp(chars[c].id, "metaknight"));
			solo.foe = c;
			solo.stage = run % STAGE_COUNT;
			if (run >= 6 && mode >= MODE_MAN10) continue; // (long)
			soloStart(mode, c, run % 5, 1 + run % 5);
			int steps;
			for (steps = 0; steps < 400 && solo.step != STEP_TITLE && solo.step != STEP_SELECT; steps++) {
				int page = soloPage();
				if (page >= 0) { pagesseen += !seen[page]; seen[page] = true; }
				if (solo.step == STEP_FIGHT) { fight(); continue; }
				if (page < 0) bad("a step without a page");
				if (solo.step == STEP_UNLOCKED) unlocks++;
				if (solo.step == STEP_CONTINUE) { continues++; soloGo(rand() % 8); }
				else soloGo(true);
			}
			if (steps == 400) bad("no end");
		}
	printf("solo: %d fights, %d ended on their own, %d continues, %d unlocks, %d of %d pages, %d problems\n",
		fights, own, continues, unlocks, pagesseen, SOLO_COUNT, problems);
	printf("%s", save.special);
	return problems != 0;
}
