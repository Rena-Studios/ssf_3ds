// Master Hand and Crazy Hand ("enemy1" and "enemy2" of the last levels): their
// clips' events and frame scripts. Frames are counted from 0; the names are the
// original's. Crazy Hand is the same turned around, faster to attack, and only
// comes in Adventure, once Master Hand is down to half its health.
#include <math.h>
#include "fighter.h"

// the labels
enum { F_IDLE = 0, F_SHOOT = 1, F_GRABREADY = 46, F_MISS = 49, F_GRAB = 54, F_POUND = 75, F_PUSH = 119, F_DRILL = 127, F_POKE = 143, F_DEAD = 186 };
#define DEAD_SOUND 195 // frames of "masterdead"

static Box place(const Hand *h, Rect r) {
	Box b = {h->x + r.x0, h->y + r.y0, r.x1 - r.x0, r.y1 - r.y0};
	return b;
}

static const HandFrame *shape(const Hand *h, int which) { return &hand_gfx[which].frames[h->frame]; }

bool handAttackBox(const Hand *h, int which, Box *b) {
	const HandFrame *f = shape(h, which);
	if (!f->has_attack) return false;
	*b = place(h, f->attack);
	return true;
}

static void gotoFrame(Match *m, int which, int frame);

// the scripts of its frames
static void frameScript(Match *m, int which) {
	Hand *h = &m->hands[which];
	Fighter *p = &m->f[0];
	switch (h->frame) {
	case 0:
		h->stopped = true;
		h->attacking = false;
		h->vulnerable = true;
		h->damage = 0;
		h->script = -1;
		p->disable = false;
		break;
	case 1: h->attacking = true; h->damage = 7; break;
	case 3: h->stopped = true; h->wait = 0; h->script = 3; break;
	case 14: case 28: if (ssfRandom() > .5f) gotoFrame(m, which, F_IDLE); break;
	case 18: case 32: m->handsounds |= 1 << HSND_SHOOT; break;
	case 46: h->wait = 0; h->attacking = true; break;
	case 48: h->script = 48; h->stopped = true; break;
	case 49: case 124: h->script = -1; break;
	case 54:
		h->damage = 1;
		h->attacking = true;
		h->vulnerable = false;
		p->disable = true;
		h->script = 54;
		m->handsounds |= 1 << HSND_CRUSH;
		break;
	case 64: h->script = 54; m->handsounds |= 1 << HSND_CRUSH; break;
	case 72: p->alpha = 100; break;
	case 74: p->alpha = 100; gotoFrame(m, which, F_IDLE); break;
	case 75: h->attacking = true; h->damage = 15; h->script = 75; break;
	case 108: h->stopped = true; h->bam = false; h->script = 108; break;
	case 119: h->attacking = true; h->damage = 1; h->script = 119; break;
	case 123: h->script = 123; h->stopped = true; break;
	case 127: h->damage = 2; h->attacking = true; break;
	case 135: h->stopped = true; h->speed = 4; h->script = 135; break;
	case 136: h->stopped = true; h->wait = 0; h->script = 136; break;
	case 137: h->stopped = true; h->wait = 0; h->hit = false; h->script = 137; break;
	case 142: p->disable = false; gotoFrame(m, which, F_IDLE); break;
	case 149: h->stopped = true; h->damage = 1; h->attacking = true; h->wait = 0; h->script = 149; break;
	case 152: case 162: case 173: m->handsounds |= 1 << HSND_POKE; break;
	case 45: case 53: case 118: case 126: case 185: gotoFrame(m, which, F_IDLE); break;
	case F_DEAD:
		h->stopped = true;
		h->dead = true;
		h->script = -1;
		h->deadtime = 0;
		p->disable = false;
		m->handsounds |= 1 << HSND_DEAD;
		if (m->hands[!which].dead || !m->hands[!which].originx) m->safe = true;
		break;
	}
}

static void gotoFrame(Match *m, int which, int frame) {
	Hand *h = &m->hands[which];
	h->frame = frame;
	h->inner = 0;
	h->stopped = false;
	frameScript(m, which);
}

// what runs every frame, set by one of the scripts
static void onEnterFrame(Match *m, int which) {
	Hand *h = &m->hands[which];
	Fighter *p = &m->f[0];
	const Stage *s = m->stage;
	const HandFrame *f = shape(h, which);
	Box all = place(h, f->whole);
	float px = fighterX(p), py = fighterTop(p), pheight = fighterBody(p).h;
	bool ground = boxHit(all, s->grounds[0]);
	switch (h->script) {
	case 3:
		if (which == 0 && h->x < s->x + s->grounds[0].w + 50) h->x += 5;
		if (which == 1 && h->x < s->x - all.w - 50) h->x -= 5; // (as it's written)
		if (h->y > py + pheight) h->y -= which ? 4 : 3;
		else if (h->y < py) h->y += 3;
		h->wait += 1 / 30.0f;
		if (h->wait >= 2.5f) h->stopped = false;
		break;
	case 48:
		h->x += h->x > px ? -6 : 6;
		if (h->y <= py) h->y += 2; // (its test to go up compares with nothing)
		h->wait += 1 / 30.0f;
		if (boxHit(place(h, f->whole), fighterBody(p)) && !p->disable) gotoFrame(m, which, F_GRAB);
		else if (h->wait >= .75f) gotoFrame(m, which, F_MISS);
		break;
	case 54: p->alpha = 0; break;
	case 75:
		if (h->y > s->y - 400) h->y -= 30;
		h->x += h->x + all.w / 2 > px ? -15 : 15;
		break;
	case 108:
		if (!ground) { h->y += 40; break; }
		if (!h->bam) m->handsounds |= 1 << HSND_BOOM;
		h->bam = true;
		h->stopped = false;
		break;
	case 119:
	case 123:
		if (!ground) h->y += 6;
		if (which ? h->x < s->x + s->grounds[0].w - 10 : h->x > s->x + 10) h->x += which ? 8 : -8;
		else if (h->script == 123) h->stopped = false;
		break;
	case 135:
		if (h->speed < 20) h->speed++;
		if (h->y > s->y - 800) h->y -= h->speed;
		else h->stopped = false;
		break;
	case 136:
		h->x += h->x > px ? -15 : 15;
		h->wait += 1 / 30.0f;
		if (h->wait >= 1) h->stopped = false;
		break;
	case 137:
		if (h->y + all.h - 20 < s->y) h->y += 25;
		if (!h->hit && ground) { h->hit = true; m->handsounds |= 1 << HSND_BOOM; }
		if (boxHit(place(h, f->whole), fighterBody(p))) p->disable = true;
		h->wait += 1 / 30.0f;
		if (h->wait >= 2.5f) h->stopped = false;
		break;
	case 149:
		h->x += h->x > px ? -4 : 4;
		if (h->y <= py) h->y += 3;
		h->wait += 1 / 30.0f;
		if (h->wait >= .75f) h->stopped = false;
		break;
	}
}

static void checkhit(Match *m, int which) {
	Hand *h = &m->hands[which];
	Fighter *p = &m->f[0];
	const HandFrame *f = shape(h, which);
	Box b;
	bool hurt = f->has_stance && fighterAttackBox(p, &b) && boxHit(place(h, f->stance), b);
	hurt |= h->vulnerable && fighterShotBox(p, &b) && boxHit(place(h, f->whole), b);
	if (h->punchwait > 0) h->punchwait--;
	if (!hurt) return;
	h->health -= (int)floorf(p->damage / 3.0f + .5f);
	p->stats.hits++;
	if (!h->punchwait) { m->handsounds |= 1 << HSND_PUNCH; h->punchwait = 8; }
	if (h->health <= 0) {
		h->health = 0;
		h->dead = true;
		gotoFrame(m, which, F_DEAD);
	}
}

static void checkattack(Match *m, int which) {
	static const int labels[] = { F_SHOOT, F_GRABREADY, F_POUND, F_PUSH, F_DRILL, F_POKE };
	Hand *h = &m->hands[which];
	if (h->attacking) return;
	h->standby += 1 / 30.0f;
	if (h->standby < (which ? 1.5f : 3)) return;
	h->standby = 0;
	if (ssfRandom() < .25f) return;
	int attack = (int)floorf(ssfRandom() * 59 + .5f) + 10;
	gotoFrame(m, which, labels[attack / 10 - 1]);
}

static void goBack(Match *m, Hand *h) {
	if (h->attacking) return;
	float x = m->stage->x + h->originx, y = m->stage->y - h->originy;
	if (h->x < x - 30) h->x += 14;
	else if (h->x >= x + 30) h->x -= 14;
	if (h->y < y - 30) h->y += 14;
	else if (h->y >= y + 30) h->y -= 14;
}

void handsStart(Match *m, const MatchSetup *setup) {
	static const int health[5] = { 180, 250, 300, 325, 360 };
	for (int i = 0; i < setup->hands; i++) {
		Hand *h = &m->hands[i];
		h->exist = i == 0;
		h->x = hand_gfx[i].x;
		h->y = hand_gfx[i].y;
		h->originx = fabsf(h->x - m->stage->x);
		h->originy = fabsf(h->y - m->stage->y);
		h->health = health[setup->difficulty];
		h->halfhealth = h->health / 2;
		gotoFrame(m, i, F_IDLE);
	}
}

void handsStep(Match *m) {
	for (int i = 0; i < 2; i++) {
		Hand *h = &m->hands[i];
		if (!h->originx) continue;
		if (!h->exist) {
			if (m->hands[0].health > m->hands[0].halfhealth) continue;
			h->exist = true;
			m->handsounds |= 1 << HSND_LAUGH;
		}
		if (!h->dead) {
			checkhit(m, i);
			if (!h->dead) { checkattack(m, i); goBack(m, h); }
		} else if (++h->deadtime == DEAD_SOUND && (m->hands[!i].dead || !m->hands[!i].originx)) {
			m->won = true;
		}
		onEnterFrame(m, i);
		if (h->stopped) h->inner++;
		else if (h->frame < HAND_FRAMES - 1) { h->frame++; h->inner = 0; frameScript(m, i); }
	}
}
