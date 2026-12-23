// camera [MATCHES]: random matches; the camera against the original's script
// (the battle clip's onClipEvent on the VS Mode page), written out below as it
// is there, every frame; player 1's respawns in the battle clip.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "draw.h"

static const double originalx = 39.35, originaly = 20;
static double X, Y; // this._x, this._y
static int panspeedx, panspeedy;

static double twips(double v) { return round(v * 20) / 20; } // what _x and _y hold

static void enterFrame(const Fighter *ground) {
	double maxmove = ground->st->maxmove;
	if (ground->dead) return;
	if (ground->movingright && X < originalx + 36) {
		if (panspeedx < 8) panspeedx++;
		X += panspeedx / 2.0;
	} else if (ground->movingleft && X > originalx - 36) {
		if (panspeedx < 8) panspeedx++;
		X -= panspeedx / 2.0;
	} else if (X != originalx && !ground->movingleft && !ground->movingright) {
		if (X < originalx && ground->speed > -maxmove + 2) {
			X += panspeedx / 2.0;
			if (panspeedx > 1) panspeedx--;
			if (X >= originalx) X = originalx;
		} else if (X > originalx && ground->speed < maxmove - 2) {
			X -= panspeedx / 2.0;
			if (panspeedx > 1) panspeedx--;
			if (X <= originalx) X = originalx;
		}
	}
	if (!ground->onground && ground->falling && Y < originaly + 36) {
		if (panspeedy < 8) panspeedy++;
		Y += panspeedy / 2.0;
	} else if (!ground->onground && !ground->falling && Y > originaly - 36) {
		if (panspeedy < 8) panspeedy++;
		Y -= panspeedy / 2.0;
	} else if (Y != originaly && ground->onground) {
		if (Y < originaly) {
			Y += panspeedy / 2.0;
			if (panspeedy > 1) panspeedy--;
			if (Y >= originaly) Y = originaly;
		} else {
			Y -= panspeedy / 2.0;
			if (panspeedy > 1) panspeedy--;
			if (Y <= originaly) Y = originaly;
		}
	}
	X = twips(X);
	Y = twips(Y);
}

int main(int argc, char **argv) {
	int matches = argc > 1 ? atoi(argv[1]) : 60, frames = 0, deaths = 0, bad = 0;
	double low = 1e9, high = -1e9;
	unsigned r = 1;
	for (int n = 1; n <= matches; n++) {
		Match m;
		Camera c;
		PadState p = {0};
		ssfSeed(n * 7919);
		matchInit(&m, &stages[STAGE_FD], n & 1, n >> 1 & 1, n % 3 == 0, true, 5, 5);
		cameraInit(&c, &m, 0);
		X = originalx; Y = originaly;
		panspeedx = panspeedy = 0;
		for (int t = 0; t < 6000 && matchWinner(&m) < 0; t++, frames++) {
			r = r * 1103515245u + 12345;
			unsigned k = r >> 16;
			if (k % 12 == 0) {
				k /= 12;
				p = (PadState){ .left = k % 3 == 0, .right = k % 3 == 1, .up = k / 3 % 5 == 0, .down = k / 15 % 8 == 0,
					.space = k / 120 % 3 == 0, .control = k / 360 % 4 == 0 };
			}
			m.f[0].pad = p;
			float before = m.f[0].clipx; // it can turn right after coming back, in the same frame
			matchStep(&m);
			cameraUpdate(&c, &m);
			enterFrame(&m.f[0]);
			if (fabs(c.panx - (X - originalx)) > .001 || fabs(c.pany - (Y - originaly)) > .001) bad++;
			float x, y, dx, dy;
			matchClip(&m, 0, &x, &y);
			if (fabsf(y - m.stage->starty[0]) > .01f) bad++; // the stage moves, not player 1
			low = fmin(low, x);
			high = fmax(high, x);
			if (m.f[0].events & FEV_DEATH) {
				deaths++;
				matchView(&m, &dx, &dy);
				char s = m.f[0].death_side;
				float middle = m.stage->x + m.stage->grounds[0].w / 2 + dx, want = s == 't' || s == 'b' ? 225 : before;
				if (fabsf(middle - want) > 20) bad++; // (its speed since, in the same frame)
			}
		}
	}
	printf("player 1's _x: %.1f to %.1f\n", low, high);
	printf("camera: %d frames, %d deaths, %d differences\n", frames, deaths, bad);
	return bad != 0;
}
