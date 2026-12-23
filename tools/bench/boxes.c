// boxes: a frame of a match with the boxes hitTest() uses, for boxes.py.
//   boxes cpu <level> <seed> <tick>...     CPU against CPU, frames at those ticks
//   boxes pose <char> <pose> <posetime> <right>   one pose of one character
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fighter.h"
#include "fighter_gfx.h"
static void dumpBox(FILE *o, const char *k, Box b) { fprintf(o, "%s %g %g %g %g\n", k, b.x, b.y, b.w, b.h); }
static void dumpFighter(FILE *o, const Fighter *f) {
	int i = animImage(f->gfx, f->pose, f->posetime, f->onground);
	if (i >= 0) {
		const SpriteImage *si = &f->gfx->images[i];
		float x = f->facingright ? f->x + si->x : f->x - si->x;
		fprintf(o, "spr %s/%02d.png %g %g %d\n", f->gfx->id, i, x, f->y + si->y, f->facingright ? 1 : -1);
	}
	dumpBox(o, "body", fighterBody(f));
	Box b;
	if (fighterAttackBox(f, &b)) dumpBox(o, "atk", b);
	fprintf(o, "dot %g %g\n", f->x, f->y);
	if (fighterShotBox(f, &b)) dumpBox(o, "atk", b);
	if (f->shot.on) {
		const ShotFrame *fr = &shot_gfx[f->shot.kind].frames[f->shot.t];
		if (fr->image >= 0) {
			float x = f->shot.mirrored ? f->shot.x - fr->x : f->shot.x + fr->x;
			fprintf(o, "spr shots/%02d.png %g %g %d\n", fr->image, x, f->shot.y + fr->y, f->shot.mirrored ? -1 : 1);
		}
	}
}
static void dump(const char *name, const Match *m, int n) {
	char p[128]; snprintf(p, sizeof p, "shots/%s.txt", name);
	FILE *o = fopen(p, "w");
	dumpBox(o, "ground", m->stage->grounds[0]);
	for (int i = 0; i < n; i++) dumpFighter(o, &m->f[i]);
	fclose(o);
}
int main(int argc, char **argv) {
	Match m;
	if (argc > 1 && !strcmp(argv[1], "pose")) {
		matchInit(&m, &stages[STAGE_FD], atoi(argv[2]), CHAR_PIKACHU, true, true, 1, 1);
		Fighter *f = &m.f[0];
		f->x = 200; f->y = 200; f->onground = true;
		f->pose = atoi(argv[3]); f->posetime = atoi(argv[4]); f->facingright = atoi(argv[5]);
		char name[64]; snprintf(name, sizeof name, "pose_%s_%s_%s_%s", argv[2], argv[3], argv[4], argv[5]);
		dump(name, &m, 1);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "shoot")) {
		// shoot <char> <right> <down>: player 1 (human) attacks once on the ground; frames shoot_<t>
		ssfSeed(1);
		int ch = atoi(argv[2]);
		matchInit(&m, &stages[STAGE_FD], ch, ch ? CHAR_MARIO : CHAR_PIKACHU, false, false, 1, 1);
		for (int t = 0; t < 60; t++) matchStep(&m); // land
		m.f[0].facingright = atoi(argv[3]); m.f[0].x = 200; m.f[1].x = m.f[0].facingright ? 200 + atoi(argv[5]) : 200 - atoi(argv[5]);
		for (int t = 0; t < 40; t++) {
			PadState pad = {0};
			if (t == 1) { pad.control = 1; pad.down = atoi(argv[4]); }
			if (t == 0) pad.down = atoi(argv[4]);
			m.f[0].pad = pad;
			matchStep(&m);
			char n[32]; snprintf(n, sizeof n, "shoot_%02d", t); dump(n, &m, 2);
			fprintf(stderr, "t%d p2 health %d hurt %d\n", t, m.f[1].health, m.f[1].hurt);
		}
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "fwd")) {
		// fwd <char> <right>: player 1 (human) does its forward attack on the ground; speed and x each frame
		ssfSeed(1);
		int ch = atoi(argv[2]);
		matchInit(&m, &stages[STAGE_FD], ch, ch ? CHAR_MARIO : CHAR_PIKACHU, false, false, 1, 1);
		for (int t = 0; t < 60; t++) matchStep(&m);
		int r = atoi(argv[3]); m.f[0].facingright = r; m.f[0].x = 270; m.f[1].x = 100;
		for (int t = 0; t < 30; t++) {
			PadState pad = {0};
			if (t == 1 || t == 2) { pad.control = 1; pad.right = r; pad.left = !r; }
			m.f[0].pad = pad;
			matchStep(&m);
			printf("t%2d pose%2d pt%2d x%7.2f speed%6.2f other x%6.1f y%6.1f sp%5.1f j%5.1f hurt%d hp%3d %s%s\n", t, m.f[0].pose, m.f[0].posetime, m.f[0].x, m.f[0].speed, m.f[1].x, m.f[1].y, m.f[1].speed, m.f[1].jump, m.f[1].hurt, m.f[1].health,
				m.f[0].attacking ? "T" : "", m.f[0].onground ? "G" : "A");
		}
		return 0;
	}
	int lv = atoi(argv[2]); ssfSeed(atoi(argv[3]));
	matchInit(&m, &stages[STAGE_FD], CHAR_MARIO, CHAR_PIKACHU, true, true, lv, lv);
	int last = 0;
	for (int k = 4; k < argc; k++) if (atoi(argv[k]) > last) last = atoi(argv[k]);
	for (int t = 0; t <= last; t++) {
		matchStep(&m);
		for (int k = 4; k < argc; k++) if (atoi(argv[k]) == t) { char n[32]; snprintf(n, sizeof n, "cpu_%d", t); dump(n, &m, 2); }
	}
}
