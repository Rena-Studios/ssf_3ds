// roster [MATCHES]: every character against every other, a CPU against a CPU
// (ASan and UBSan watch), and what each did over all its matches. Before that,
// every attack of every character from the pad: its projectiles and changes.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fighter.h"
#include "fighter_gfx.h"

// a character's attack from the pad: which projectiles it made, who it became
static int perform(int ch, int player, int move) {
	Match m;
	int bad = 0;
	bool made[SHOT_COUNT] = {false}, posed[POSE_HURT + 1] = {false};
	ssfSeed(5);
	matchInit(&m, &stages[STAGE_FD], player ? CHAR_CLOUD : ch, player ? ch : CHAR_CLOUD, false, false, 1, 1);
	Fighter *f = &m.f[player];
	for (int t = 0; t < 60; t++) matchStep(&m); // they land
	const CharStats *was = f->st;
	for (int t = 0; t < 70; t++) {
		PadState p = {0};
		bool air = move == 4;
		if (air && t < 4) p.space = true;
		if (t >= (air ? 8 : 2) && t < (air ? 14 : 8)) {
			p.control = t >= (air ? 9 : 4);
			p.right = move == 1; p.up = move == 2; p.down = move >= 3;
		}
		f->pad = p;
		matchStep(&m);
		if (f->st == was) posed[f->pose] = true;
		if (f->shot.on) made[f->shot.kind] = true;
	}
	for (int i = 0; i < charGfx(was->id)->spawn_count; i++) {
		const ShotSpawn *s = &charGfx(was->id)->spawns[i];
		if (posed[s->pose] && !made[s->shot] && f->st == was) {
			printf("%s, player %d, move %d: %s missing\n", was->id, player + 1, move, shot_gfx[s->shot].sheet);
			bad++;
		}
	}
	if (move == 3 && !posed[POSE_ROLL]) { // down + attack on the ground
		printf("%s, player %d: no special attack\n", was->id, player + 1);
		bad++;
	}
	if (was->becomes >= 0 && posed[was->becomespose] && f->st == was) {
		printf("%s, player %d, move %d: still %s\n", was->id, player + 1, move, was->id);
		bad++;
	}
	if (getenv("V")) {
		printf("%s %d:", was->id, move);
		for (int i = 0; i <= POSE_HURT; i++) if (posed[i]) printf(" %d", i);
		for (int i = 0; i < SHOT_COUNT; i++) if (made[i]) printf(" %s", shot_gfx[i].sheet);
		printf(" -> %s\n", f->st->id);
	}
	return bad;
}

// after a KO, the character's jumps, right away or later: the top isn't a KO again
static int comeBack(int ch, int stage) {
	for (int wait = 0; wait < 60; wait += 6) {
		const Stage *s = &stages[stage];
		Match m;
		ssfSeed(5);
		matchInit(&m, s, ch, CHAR_CLOUD, false, false, 1, 1);
		Fighter *f = &m.f[0];
		f->x = s->x + 300;
		f->y = s->y + s->bottombounds + 400;
		f->onground = false;
		for (int t = 0; t < 10 && !f->deaths; t++) matchStep(&m);
		for (int t = 0; t < 200 && f->deaths == 1 && f->back; t++) {
			f->pad.space = t >= wait;
			matchStep(&m);
		}
		if (f->deaths != 1 && f->death_side == 't') { printf("%s, %s: a KO by the top right after coming back\n", chars[ch].id, s->id); return 1; }
	}
	return 0;
}

int main(int argc, char **argv) {
	int rounds = argc > 1 ? atoi(argv[1]) : 1, bad = 0;
	for (int i = 0; i < CHAR_COUNT * 2; i++)
		for (int move = 0; move < 5; move++) bad += perform(i / 2, i & 1, move);
	for (int i = 0; i < CHAR_COUNT * STAGE_COUNT; i++) bad += comeBack(i / STAGE_COUNT, i % STAGE_COUNT);
	static int wins[CHAR_COUNT], played[CHAR_COUNT], shots[CHAR_COUNT], shothits[CHAR_COUNT], changes[CHAR_COUNT], unfinished, poses[CHAR_COUNT];
	static double dealt[CHAR_COUNT];
	for (int r = 0; r < rounds; r++)
		for (int a = 0; a < CHAR_COUNT; a++)
			for (int b = 0; b < CHAR_COUNT; b++) {
				Match m;
				ssfSeed(1 + r * 10007 + a * 101 + b);
				matchInit(&m, &stages[STAGE_FD], a, b, true, true, 9, 9);
				int c[2] = {a, b}, t;
				for (t = 0; t < 9000 && matchWinner(&m) < 0; t++) {
					const CharStats *st[2] = {m.f[0].st, m.f[1].st};
					int h[2] = {m.f[0].health, m.f[1].health};
					matchStep(&m);
					for (int i = 0; i < 2; i++) {
						Fighter *f = &m.f[i];
						if (!isfinite(f->x) || !isfinite(f->y) || !isfinite(f->speed)) { printf("%s: not a number\n", chars[c[i]].id); return 1; }
						poses[f->ch] |= 1 << f->pose;
						if (f->st != st[i]) changes[c[i]]++;
						if (f->shot.on && f->shot.t == 0) shots[f->ch]++;
						if (m.f[i ^ 1].health > h[i ^ 1]) dealt[c[i]] += m.f[i ^ 1].health - h[i ^ 1];
						Box s;
						if (fighterShotBox(f, &s) && m.f[i ^ 1].health > h[i ^ 1]) shothits[f->ch]++;
					}
				}
				played[a]++; played[b]++;
				int w = matchWinner(&m);
				if (w < 0) unfinished++;
				else wins[c[w]]++;
			}
	for (int i = 0; i < CHAR_COUNT; i++) {
		printf("%-14s wins %3d%%  damage %5.0f  shots %5d (%d hit)  changes %d  poses %x\n", chars[i].id, 100 * wins[i] / played[i], dealt[i] / played[i], shots[i], shothits[i], changes[i], poses[i]);
	}
	printf("roster: %d characters, %d unfinished, %d problems\n", CHAR_COUNT, unfinished, bad);
	return bad != 0;
}
