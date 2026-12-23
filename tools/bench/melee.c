// melee [level]: matches of three and four CPUs on every stage, in every game
// type, by lives and by time. Checks that each ends with a winner of the right side,
// that nobody is hit by its own side, that points add up, and that players
// stand on each ground and platform.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fighter.h"
#include "item.h"

int main(int argc, char **argv) {
	int level = argc > 1 ? atoi(argv[1]) : 5, matches = 0, bad = 0, items[ITEM_COUNT] = {0}, thrown[ITEM_COUNT] = {0};
	for (int s = 0; s < STAGE_COUNT; s++) {
		const Stage *st = &stages[s];
		int stood[MAX_GROUNDS + MAX_PLATFORMS] = {0}, deaths = 0, suicides = 0, draws = 0;
		long frames = 0;
		for (int n = 0; n < GAME_COUNT * 6; n++) {
			MatchSetup setup = { .stage = st, .game = n % GAME_COUNT, .uselives = n % 3 != 2, .timer = n % 3 != 0,
				.lives = 3, .minutes = 2, .knock = 1, .itemchance = n % 2 ? .5f : 0 };
			for (int i = 0; i < 4; i++) {
				setup.p[i].exist = i < 3 || n % 4;
				setup.p[i].cpu = true;
				setup.p[i].character = (n * 4 + i * 7 + s) % CHAR_COUNT;
				setup.p[i].level = level;
			}
			ssfSeed(n * 7919 + s);
			Match m;
			matchStart(&m, &setup);
			int t = 0, w, was[MAX_ITEMS] = {0}, used[MAX_ITEMS] = {0};
			while ((w = matchWinner(&m)) < 0 && t++ < 40000) {
				matchStep(&m);
				for (int k = 0; k < MAX_ITEMS; k++) {
					Item *it = &m.items[k];
					if (!it->on) { if (was[k]) was[k] = 0; continue; }
					if (!was[k]) { was[k] = 1; items[it->kind]++; }
					if (it->thrown && !used[k]) { used[k] = 1; thrown[it->kind]++; }
					if (!it->thrown) used[k] = 0;
					if (!isfinite(it->x) || !isfinite(it->y) || it->t >= item_defs[it->kind].count) { bad++; printf("item lost\n"); }
				}
				for (int i = 0; i < 4; i++)
					if (m.f[i].holding >= 0 && (!m.items[m.f[i].holding].on || m.items[m.f[i].holding].player != i + 1)) { bad++; printf("%s: holds nothing\n", st->id); }
				int points = 0, falls = 0, kills = 0;
				for (int i = 0; i < 4; i++) {
					Fighter *f = &m.f[i];
					points += f->points; falls += f->deaths; kills += f->kills;
					if (f->lasthit && (f->lasthit == i + 1 || (!setup.itemchance && sameTeam(&m, i, f->lasthit - 1)))) { bad++; printf("%s: hit by its own side\n", st->id); }
					if (!isfinite(f->x) || !isfinite(f->y)) { bad++; printf("%s: lost\n", st->id); }
					if (f->dead || !f->onground) continue;
					for (int k = 0; k < st->ground_count + st->platform_count; k++) {
						Box b = k < st->ground_count ? st->grounds[k] : st->platforms[k - st->ground_count];
						if (fabsf(f->y - b.y) < 6 && f->x > b.x && f->x < b.x + b.w) stood[k]++;
					}
				}
				if (points != kills - falls) { bad++; printf("%s: points\n", st->id); }
			}
			frames += t;
			matches++;
			if (w < 0) { bad++; printf("%s: match %d never ends\n", st->id, n); }
			if (w == WIN_DRAW) draws++;
			if (setup.uselives && !m.timeup)
				for (int i = 0; i < 4; i++)
					if (w < WIN_DRAW && m.f[i].exist && !m.f[i].dead && !sameTeam(&m, i, w)) { bad++; printf("%s: not over\n", st->id); }
			if (m.timeup && t != 2 * 60 * 33 + 1 && t > 2 * 60 * 40) { bad++; printf("%s: time up at %d\n", st->id, t); }
			for (int i = 0; i < 4; i++) { deaths += m.f[i].deaths; suicides += m.f[i].suicides; }
		}
		printf("%-17s %6ld frames, %3d falls (%3d alone), %d draws, stood on:", st->id, frames, deaths, suicides, draws);
		for (int k = 0; k < st->ground_count + st->platform_count; k++) {
			printf(" %d", stood[k]);
			if (!stood[k]) printf("(!)");
		}
		printf("\n");
	}
	printf("items (seen/used):");
	for (int i = 0; i < ITEM_COUNT; i++) printf(" %d/%d", items[i], thrown[i]);
	printf("\n");
	printf("melee: %d matches on %d stages, %d problems\n", matches, STAGE_COUNT, bad);
	return bad != 0;
}
