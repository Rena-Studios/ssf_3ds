// The items: the scripts of the clips "item1" to "item10", itemWait() of the
// battle clip, and the players' checkItem(). An item's clip is on a frame (t)
// and plays or not; the names are the original's.
#include <math.h>
#include <string.h>
#include "item.h"

// --- places ---

static Box placed(const Item *it, float ox, float oy, Rect r) {
	Box b;
	b.x = it->mirrored ? it->x - (ox + r.x1) : it->x + ox + r.x0;
	b.w = r.x1 - r.x0;
	b.y = it->y + oy + r.y0;
	b.h = r.y1 - r.y0;
	return b;
}

static void grow(Box *b, bool *any, Box c) {
	if (c.w <= 0 && c.h <= 0) return;
	if (!*any) { *b = c; *any = true; return; }
	float x1 = fmaxf(b->x + b->w, c.x + c.w), y1 = fmaxf(b->y + b->h, c.y + c.h);
	b->x = fminf(b->x, c.x);
	b->y = fminf(b->y, c.y);
	b->w = x1 - b->x;
	b->h = y1 - b->y;
}

static const ItemClipFrame *clipFrame(int clip, int t) {
	const ItemClip *c = &item_clips[clip];
	return &c->frames[t % c->count];
}

Box itemBounds(const Item *it) {
	const ItemFrame *f = &item_defs[it->kind].frames[it->t];
	Box b = {it->x, it->y, 0, 0};
	bool any = false;
	if (f->pic >= 0) grow(&b, &any, placed(it, f->px, f->py, clipFrame(f->pic, it->pict)->box));
	if (f->atk >= 0) grow(&b, &any, placed(it, f->ax, f->ay, clipFrame(f->atk, it->atkt)->box));
	if (f->has_box) grow(&b, &any, placed(it, 0, 0, f->box));
	return b;
}

bool itemAttackBox(const Item *it, Box *b) {
	const ItemFrame *f = &item_defs[it->kind].frames[it->t];
	if (f->has_box) *b = placed(it, 0, 0, f->box);
	else if (f->atk >= 0) *b = placed(it, f->ax, f->ay, clipFrame(f->atk, it->atkt)->box);
	else return false;
	return b->w > 0;
}

bool itemPicture(const Item *it, int which, int *image, float *x, float *y) {
	const ItemFrame *f = &item_defs[it->kind].frames[it->t];
	int clip = which ? f->atk : f->pic;
	if (clip < 0) return false;
	const ItemClipFrame *c = clipFrame(clip, which ? it->atkt : it->pict);
	if (c->image < 0) return false;
	*image = c->image;
	*x = (which ? f->ax : f->px) + c->x;
	*y = (which ? f->ay : f->py) + c->y;
	return true;
}

// ground1 to ground20, platform1 to platform30, ground
static bool onGround(const Match *m, const Item *it) {
	const Stage *s = m->stage;
	Box b = itemBounds(it);
	for (int i = 0; i < s->ground_count; i++) if (boxHit(s->grounds[i], b)) return true;
	for (int i = 0; i < s->platform_count; i++) if (boxHit(s->platforms[i], b)) return true;
	return false;
}

// --- the clips' scripts ---

static void sound(Match *m, int s) { m->itemsounds |= 1u << s; }

// (An item set off in a player's hands by another is let go of too. In the
// original the flag cleared can be the other player's.)
static void unhold(Match *m, const Item *it) {
	for (int i = 0; i < MAX_PLAYERS; i++)
		if (m->f[i].holding == it - m->items) m->f[i].holding = -1;
}

// the script of the frame the clip has just come to
static void frameScript(Match *m, Item *it) {
	const ItemDef *d = &item_defs[it->kind];
	int t = it->t;
	bool normal = t == d->labels[LABEL_NORMAL], up = t == d->labels[LABEL_UP], down = t == d->labels[LABEL_DOWN];
	switch (it->kind) {
	case ITEM_SHELL: case ITEM_BOMB: case ITEM_MINE:
		if (!normal && !up && !down) {
			// the frame after each throw: removeMovieClip()
			if (t && d->frames[t].pic < 0 && d->frames[t].atk < 0 && !d->frames[t].has_box) it->on = false;
			return;
		}
		unhold(m, it);
		it->thrown = true;
		it->active = true;
		it->pickedup = false;
		if (it->kind != ITEM_SHELL || !normal) it->onground = false;
		sound(m, ISND_THROW);
		return;
	case ITEM_HEART: case ITEM_TOMATO:
		if (t != 1) return;
		sound(m, ISND_HEAL);
		unhold(m, it);
		it->active = true;
		it->pickedup = false;
		it->thrown = true;
		it->restore = it->kind == ITEM_HEART ? 100 : 50;
		it->playing = false;
		return;
	case ITEM_FLIPPER:
		if (normal || up || down) {
			it->timer = 0;
			it->thrown = true;
			it->active = true;
			it->pickedup = true;
			unhold(m, it);
			it->player = 0;
		} else if (t == 10 || t == 22 || t == 35) it->playing = false; // "wait1", "wait2", "wait3"
		return;
	}
	// the ones that are kept: the saber, the bat, the fan and the flower
	int last = it->kind == ITEM_BAT ? 28 : d->labels[LABEL_UP] - 1; // the end of "normal"
	int uses = it->kind == ITEM_BAT ? 5 : 10;
	if (normal || up || down || (it->kind == ITEM_BAT && t == 75)) {
		it->thrown = true;
		it->active = true;
		it->pickedup = true;
		it->uses++;
	}
	if (normal) {
		if (it->kind == ITEM_SABER) sound(m, ISND_SABER);
		if (it->kind == ITEM_FAN) sound(m, ISND_FAN);
		if (it->kind == ITEM_FLOWER) sound(m, ISND_FIRE);
		// in the air, the bat goes to "normal2"
		if (it->kind == ITEM_BAT && it->player > 0 && !m->f[it->player - 1].onground) {
			it->t = 75;
			frameScript(m, it);
		}
	} else if (up || down) {
		unhold(m, it);
		if (it->kind == ITEM_BAT) it->damage = 6;
		if (it->kind != ITEM_BAT || down) sound(m, ISND_TOSS); // (its "up" has no Sound object)
	} else if (t == last || (it->kind == ITEM_BAT && t == 82)) {
		if (it->uses >= uses) { unhold(m, it); it->on = false; return; }
		// gotoAndStop("inactive"): the item stays "active", without an attackbox
		it->t = d->inactive;
		it->playing = false;
	} else if (t && d->frames[t].pic < 0 && !d->frames[t].has_box && t > d->labels[LABEL_UP]) {
		it->on = false;
	}
}

// gotoAndPlay()
static void gotoFrame(Match *m, Item *it, int t) {
	if (t < 0) return; // no such label: nothing happens
	it->t = t;
	it->playing = true;
	it->pict = 0;
	it->atkt = 0;
	frameScript(m, it);
}

// play()
static void playOn(Match *m, Item *it) { gotoFrame(m, it, it->t + 1); }

// a player touched by a bomb or a mine stops
static void stopPlayer(Match *m, int i) {
	m->f[i].speed = 0;
	m->f[i].jump = 0;
}

static bool touches(const Match *m, int i, Box b) {
	const Fighter *f = &m->f[i];
	return f->exist && !f->dead && boxHit(fighterBody(f), b);
}

// onClipEvent(enterFrame) of the clip inside
static void clipEvents(Match *m, Item *it) {
	Box b;
	if (!it->on || !it->thrown || !itemAttackBox(it, &b)) return;
	if (it->kind == ITEM_BOMB && !it->done) {
		for (int i = 0; i < MAX_PLAYERS; i++)
			if (it->onground || (touches(m, i, b) && i + 1 != it->player)) {
				stopPlayer(m, i); // (on the ground, that's player 1)
				it->playing = false;
				it->done = true;
				break;
			}
	} else if (it->kind == ITEM_MINE && it->bombset && !it->done) {
		for (int i = 0; i < MAX_PLAYERS; i++)
			if (touches(m, i, b)) {
				if (i + 1 == it->player) it->player = 0;
				it->atkt = 3; // "explode" is next
				stopPlayer(m, i);
				it->done = true;
				break;
			}
	} else if (it->kind == ITEM_BAT && it->t >= 19 && it->t <= 21) {
		// (it tests "player"+i !== 1, always true, and player 1's own speed is on
		// another clip: 25 times twice for players 2 to 4, nothing for player 1)
		for (int i = 0; i < MAX_PLAYERS; i++)
			if (touches(m, i, b)) {
				sound(m, ISND_BAT);
				if (i > 0) m->f[i].speed *= 25 * 25;
			}
	} else if (it->kind == ITEM_FLIPPER && !it->playing) {
		if (++it->timer >= 30 * 10) { it->on = false; return; }
		for (int i = 0; i < MAX_PLAYERS; i++) if (touches(m, i, b)) sound(m, ISND_FLIPPER);
	}
}

// onEnterFrame
static void enterFrame(Match *m, Item *it) {
	Box b;
	bool heals = it->kind == ITEM_HEART || it->kind == ITEM_TOMATO;
	if (heals && it->thrown) {
		Fighter *f = it->player > 0 ? &m->f[it->player - 1] : NULL;
		if (f && it->restore > 0 && f->health > 0) { f->health--; it->restore--; f->healed++; }
		else it->on = false;
		return;
	}
	if (it->thrown) {
		if (itemAttackBox(it, &b))
			for (int i = 0; i < MAX_ITEMS; i++) {
				Item *o = &m->items[i];
				if (o->on && o->kind == ITEM_BOMB && !o->active && boxHit(b, itemBounds(o))) {
					o->player = it->player;
					playOn(m, o);
				}
			}
		// a shell at rest that's touched goes off by itself
		if (it->kind != ITEM_BOMB && it->kind != ITEM_MINE)
			for (int i = 0; i < MAX_ITEMS; i++) {
				Item *o = &m->items[i];
				if (o->on && o->kind == ITEM_SHELL && !o->active && o->x != it->x && boxHit(itemBounds(it), itemBounds(o))) {
					gotoFrame(m, o, item_defs[ITEM_SHELL].labels[LABEL_NORMAL]);
					o->player = it->player;
				}
			}
		if (it->kind == ITEM_FLIPPER) return;
	}
	bool on = onGround(m, it);
	if (it->kind == ITEM_MINE && it->thrown && on) {
		it->playing = false;
		if (!it->onground) {
			it->atkt = 2; // "before"
			it->bombset = true;
			sound(m, ISND_CLICK);
		}
	}
	it->onground = on;
	if (!on && !it->pickedup) it->y += it->kind == ITEM_SHELL && it->thrown ? 10 : 5;
	if (it->thrown) return;
	if (!it->pickedup && ++it->wait > 30 * 20) { it->on = false; return; }
	if (it->pickedup && heals) playOn(m, it);
}

// the clips inside play on
static void playClips(Match *m, Item *it) {
	const ItemFrame *f = &item_defs[it->kind].frames[it->t];
	if (f->pic >= 0) {
		int n = item_clips[f->pic].count;
		// (the sparkles stop on their last frame)
		if (it->kind == ITEM_HEART || it->kind == ITEM_TOMATO) { if (it->pict < n - 1) it->pict++; }
		else it->pict = (it->pict + 1) % n;
	}
	if (f->atk < 0) return;
	int n = item_clips[f->atk].count;
	if (it->kind == ITEM_BOMB || it->kind == ITEM_MINE) {
		if (!it->done) return;
		if (++it->atkt == (it->kind == ITEM_BOMB ? 1 : 4)) sound(m, ISND_EXPLODE);
		if (it->atkt >= n - 1) it->on = false; // _parent.removeMovieClip()
	} else if (it->kind == ITEM_FLOWER) {
		if (it->atkt < n - 1) it->atkt++;
	} else it->atkt = (it->atkt + 1) % n;
}

void itemsStep(Match *m) {
	for (int i = 0; i < MAX_ITEMS; i++) {
		Item *it = &m->items[i];
		if (!it->on) continue;
		int atk = item_defs[it->kind].frames[it->t].atk;
		enterFrame(m, it);
		clipEvents(m, it);
		if (!it->on) continue;
		playClips(m, it);
		if (!it->on || !it->playing) continue;
		if (++it->t >= item_defs[it->kind].count) { it->on = false; continue; }
		if (atk != item_defs[it->kind].frames[it->t].atk) it->atkt = 0;
		frameScript(m, it);
	}
}

// --- appearing ---

void itemCreate(Match *m, int kind, float x, float y) {
	static const int damage[ITEM_COUNT] = { 9, 50, 9, 9, 50, 9, 40, 2, 5, 6 };
	Item *it = &m->items[m->itemnext];
	// (a clip made at a taken depth takes its place: whoever held it lets go)
	for (int i = 0; i < MAX_PLAYERS; i++) if (m->f[i].holding == m->itemnext) m->f[i].holding = -1;
	if (m->itemnext == 9) for (int i = 0; i < MAX_PLAYERS; i++) m->f[i].shot.on = false; // the projectiles' depth
	memset(it, 0, sizeof *it);
	it->on = true;
	it->kind = kind;
	it->damage = damage[kind];
	it->x = x;
	it->y = y;
	m->itemnext = (m->itemnext + 1) % MAX_ITEMS;
}

void itemsAppear(Match *m) {
	if (++m->itemwait < 210) return;
	m->itemwait = 0;
	if (ssfRandom() > m->itemchance || m->itemchance <= 0) return;
	float x1 = ssfRandom() * m->stage->grounds[0].w;
	// its _y is "parent.ground._y-300", which isn't a number: it stays at 0, the
	// top of the battle clip, wherever the stage is
	float dx, dy;
	matchView(m, &dx, &dy);
	// Math.round(Math.random()*(10-1))+1
	itemCreate(m, (int)floorf(ssfRandom() * 9 + .5f), m->stage->x + x1, -dy);
	sound(m, ISND_APPEAR);
}

// --- the players ---

void itemsCheck(Match *m, Fighter *f) {
	f->pickupwait++;
	for (int i = 0; i < (f->index == 0 ? MAX_ITEMS : MAX_ITEMS - 1); i++) {
		Item *it = &m->items[i];
		if (!it->on || it->pickedup || it->active || f->holding >= 0 || !f->onground || f->pickupwait <= 15) continue;
		if (!f->cpu && !f->pad.control) continue;
		if (!boxHit(fighterBody(f), itemBounds(it))) continue;
		f->holding = i;
		it->pickedup = true;
		it->player = f->index + 1;
		it->mirrored = !f->facingright;
		sound(m, ISND_PICKUP);
	}
	if (f->holding < 0) return;
	Item *it = &m->items[f->holding];
	f->throwwait++;
	it->x = fighterX(f) + fighterBody(f).w / 2;
	if (!f->facingright && !(f->index == 0 && f->cpu)) it->x -= itemBounds(it).w;
	it->y = fighterTop(f) - 30;
	if (f->throwwait <= 15) return;
	int label = -1;
	if (f->cpu) {
		if (!f->attacking) return;
		label = f->attacktype;
	} else {
		if (!f->pad.control) return;
		if (f->pad.up) label = LABEL_UP;
		else if (f->pad.down) label = f->onground ? -1 : LABEL_DOWN;
		else label = LABEL_NORMAL;
		if (label < 0) return;
	}
	f->throwwait = 0;
	f->pickupwait = 0;
	it->facing = f->facingright ? 'r' : 'l';
	if (label >= 0) gotoFrame(m, it, item_defs[it->kind].labels[label]);
}

void itemsHit(Match *m, Fighter *f) {
	for (int i = 0; i < MAX_ITEMS - 1; i++) {
		Item *it = &m->items[i];
		Box b;
		// (its own side's too: the test on the teams is written so that it's always true)
		if (!it->on || !it->active || it->player == f->index + 1 || !it->damage || !itemAttackBox(it, &b)) continue;
		if (boxHit(fighterBody(f), b)) fighterHurt(m, f, it->damage, it->player, it->facing);
	}
}

void itemsDrop(Match *m, Fighter *f) {
	if (f->holding < 0) return;
	m->items[f->holding].on = false;
	f->holding = -1;
	f->throwwait = 0;
	f->pickupwait = 0;
}

void itemsTurn(Match *m, Fighter *f) {
	if (f->holding < 0) return;
	Item *it = &m->items[f->holding];
	it->x += (f->facingright ? -1 : 1) * itemBounds(it).w;
	it->mirrored = !f->facingright;
}
