#include <stdio.h>
#include <stdlib.h>
#include "fighter.h"
// cpuvcpu [level] [ticks] [seed] [p1char] [p2char]: a CPU against a CPU, the hits and deaths
int main(int argc, char **argv) {
	Match m; int lv = argc > 1 ? atoi(argv[1]) : 5, n = argc > 2 ? atoi(argv[2]) : 3000, verbose = getenv("V") != NULL;
	ssfSeed(argc > 3 ? atoi(argv[3]) : 7);
	int c1 = argc > 4 ? atoi(argv[4]) : CHAR_MARIO, c2 = argc > 5 ? atoi(argv[5]) : CHAR_PIKACHU;
	matchInit(&m, &stages[STAGE_FD], c1, c2, true, true, lv, lv);
	int hurts[2] = {0}, attacks[2] = {0}, hitframes[2] = {0}, shots[2] = {0}, shothits[2] = {0}, t;
	for (t = 0; t < n; t++) {
		int h0[2] = {m.f[0].health, m.f[1].health};
		matchStep(&m);
		for (int i = 0; i < 2; i++) { Fighter *f = &m.f[i], *o = &m.f[i ^ 1]; Box b;
			if (f->shot.on && f->shot.t == 0) { shots[i]++; if (getenv("SHOTS")) printf("t%d shot p%d kind%d x%.1f y%.1f m%d\n", t, i, f->shot.kind, f->shot.x, f->shot.y, f->shot.mirrored); }
			if (fighterShotBox(o, &b) && boxHit(fighterBody(f), b) && !f->fading) shothits[i ^ 1]++;
			if (f->events & FEV_HURT) hurts[i]++;
			if (f->events & FEV_ATTACK) attacks[i]++;
			if (f->health > h0[i]) hitframes[i]++;
			if (verbose || (f->events & (FEV_HURT|FEV_DEATH)))
				printf("t%4d p%d x%6.1f y%6.1f sp%6.1f j%5.1f hp%3d lives%d %s%s%s%s pose%d ev%x\n", t, i, f->x, f->y, f->speed, f->jump, f->health, f->lives,
					f->onground ? "G" : "A", f->hurt ? "H" : "", f->attacking ? "T" : "", f->cliff ? "C" : "", f->pose, f->events);
		}
		if (matchWinner(&m) >= 0) { printf("winner p%d at t%d\n", matchWinner(&m), t); break; }
	}
	printf("shots %d %d shot hit frames %d %d | ", shots[0], shots[1], shothits[0], shothits[1]);
	printf("SD %d %d KO %d %d attacks %d %d hurts %d %d hitframes %d %d health %d %d lives %d %d ticks %d\n", m.f[0].suicides, m.f[1].suicides, m.f[0].kills, m.f[1].kills,
		attacks[0], attacks[1], hurts[0], hurts[1], hitframes[0], hitframes[1], m.f[0].health, m.f[1].health, m.f[0].lives, m.f[1].lives, t);
}
