#include <string.h>
#include "fighter_gfx.h"

const CharGfx *charGfx(const char *id) {
	for (int i = 0; i < char_gfx_count; i++)
		if (!strcmp(char_gfx[i].id, id)) return &char_gfx[i];
	return NULL;
}

static const AnimFrame *frameAt(const Anim *a, int t) {
	for (int i = 0; i < a->count; i++) {
		if (t < a->frames[i].frames) return &a->frames[i];
		t -= a->frames[i].frames;
	}
	return a->count ? &a->frames[a->count - 1] : NULL;
}

int animLength(const CharGfx *g, Pose pose) {
	const Anim *a = &g->poses[pose];
	int n = 0;
	for (int i = 0; i < a->count; i++) n += a->frames[i].frames;
	return n;
}

// the frame a pose shows posetime frames after it started
static const AnimFrame *animFrame(const CharGfx *g, Pose pose, int posetime, bool onground) {
	const Anim *a = &g->poses[pose];
	int n = animLength(g, pose);
	if (posetime < n || !n) return frameAt(a, posetime);
	switch (a->end) {
	case ANIM_LOOP: return frameAt(a, posetime % n);
	case ANIM_FALL: return animFrame(g, POSE_FALL, posetime - n, onground);
	case ANIM_FALL_IN_AIR:
		if (!onground) return animFrame(g, POSE_FALL, posetime - n, onground);
		return frameAt(a, n - 1);
	default: return frameAt(a, n - 1);
	}
}

int animImage(const CharGfx *g, Pose pose, int posetime, bool onground) {
	const AnimFrame *f = animFrame(g, pose, posetime, onground);
	return f ? f->image : -1;
}

Rect animBody(const CharGfx *g, Pose pose, int posetime, bool onground) {
	const AnimFrame *f = animFrame(g, pose, posetime, onground);
	if (!f) { Rect r = {0, 0, 0, 0}; return r; }
	return g->bodies[f->body];
}

float animCenter(const CharGfx *g, Pose pose, int posetime, bool onground) {
	int i = g ? animImage(g, pose, posetime, onground) : -1;
	if (i < 0) return 0;
	return g->images[i].x + g->images[i].w / 2.0f;
}
