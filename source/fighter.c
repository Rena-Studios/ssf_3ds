// The players' code, from SSFplayer1.as (player 1, on the stage clip) and
// SSFplayer2.as (player 2, on its own clip). Function names are the
// original's; the CPU's versions end in 2 (they target player 2 in
// SSFplayer1.as). Comments mark where the original does something odd that is
// kept on purpose.
#include <math.h>
#include <string.h>
#include "fighter.h"
#include "item.h"
#include "fighter_gfx.h"

// player._y + newone = the ground's y when standing (VS Mode)
#define NEWONE 36.5f

static unsigned rng = 0x2F6E2B1u;
void ssfSeed(unsigned s) { rng = s ? s : 1; }
float ssfRandom(void) {
	rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
	return (rng >> 8) * (1.0f / 16777216.0f);
}

// _parent.player1._x, _y: the player clip's origin. The character clip is
// attached at 0, 0 in it; facing left, the player clip is mirrored. The
// original's code measures everything from there, not from the feet.
static float holderX(const Fighter *f) {
	float ox = f->gfx ? f->gfx->originx * f->scale : 0;
	return f->facingright ? f->x + ox : f->x - ox;
}

static float topOf(const Fighter *f) { return f->y + (f->gfx ? f->gfx->originy : -NEWONE) * f->scale; }

// the feet for a player clip at x, y
static void placeHolder(Fighter *f, float x, float y) {
	float ox = f->gfx ? f->gfx->originx * f->scale : 0;
	f->x = f->facingright ? x - ox : x + ox;
	f->y = y - (f->gfx ? f->gfx->originy : -NEWONE) * f->scale;
}

// A box of the character clip (relative to the feet, facing right) on the
// stage: the player clip is mirrored when facing left.
static Box place(const Fighter *f, Rect r) {
	Box b;
	float k = f->scale;
	if (f->facingright) b.x = f->x + r.x0 * k;
	else b.x = f->x - r.x1 * k;
	b.w = (r.x1 - r.x0) * k;
	b.y = f->y + r.y0 * k;
	b.h = (r.y1 - r.y0) * k;
	return b;
}

// The player is tested by its clip's bounds (player1.player1.hitTest(...),
// ground.hitTest(player1)): the bounds of everything in the character clip at
// that frame, the pose's drawing and its detection boxes, attackbox included.
// Without animations: the placeholder block.
Box fighterBody(const Fighter *f) {
	if (!f->gfx) {
		Box b = { f->x - BLOCK_W / 2, f->y - BLOCK_H, BLOCK_W, BLOCK_H };
		return b;
	}
	return place(f, animBody(f->gfx, f->pose, f->posetime, f->onground));
}

// player1.player1.feet: the label's "feet" box (it moves with some poses)
static Box feet(const Fighter *f) {
	if (!f->gfx) {
		Box b = { f->x - 9, f->y, 18, .8f };
		return b;
	}
	return place(f, f->gfx->poses[f->pose].feet);
}

// player1.player1.attackbox: the box on the Detection layer of the label the
// character clip is on. It is there for the whole pose, attacking or not
// (Mario's jump hurts), and hits with whatever "damage" was last set.
bool fighterAttackBox(const Fighter *f, Box *b) {
	if (f->dead || !f->gfx || !f->gfx->poses[f->pose].has_attack) return false;
	*b = place(f, f->gfx->poses[f->pose].attack);
	return true;
}


bool fighterShotBox(const Fighter *f, Box *b) {
	const Shot *s = &f->shot;
	if (!s->on) return false;
	const ShotFrame *fr = &shot_gfx[s->kind].frames[s->t];
	if (!fr->hits) return false;
	Rect r = fr->bounds;
	b->x = s->mirrored ? s->x - r.x1 : s->x + r.x0;
	b->y = s->y + r.y0;
	b->w = r.x1 - r.x0;
	b->h = r.y1 - r.y0;
	return true;
}

// A frame script of a pose's clip: createEmptyMovieClip("p1attackbox", 10),
// attachMovie("fireball") in it, placed from the player clip's _x, _y, _width
// and _height. Every player's projectile is made at depth 10 of the stage,
// and a clip made at a taken depth replaces the one there: a new projectile
// removes the other player's too.
static void spawnShot(Match *m, Fighter *f, const ShotSpawn *sp) {
	for (int i = 0; i < MAX_PLAYERS; i++) m->f[i].shot.on = false;
	m->items[9].on = false; // ("item10" is at that depth)
	for (int i = 0; i < MAX_PLAYERS; i++) if (m->f[i].holding == 9) m->f[i].holding = -1;
	Box body = fighterBody(f);
	Shot *s = &f->shot;
	s->on = true;
	s->kind = sp->shot;
	s->t = 0;
	s->x = holderX(f) + body.w * sp->wx + sp->cx;
	s->y = topOf(f) + body.h * sp->hy + sp->cy;
	s->mirrored = !f->facingright && sp->mirror;
	if (!f->facingright) s->x -= body.w * sp->lw + sp->lc;
}

// the projectile clip plays on; its last frame removes it (removeMovieClip)
static void advanceShot(Fighter *f) {
	Shot *s = &f->shot;
	if (!s->on || ++s->t < shot_gfx[s->kind].count) return;
	if (shot_gfx[s->kind].stays) s->t--;
	else s->on = false;
}

float fighterX(const Fighter *f) { return holderX(f); }
float fighterTop(const Fighter *f) { return topOf(f); }
Box fighterFeet(const Fighter *f) { return feet(f); }

// the one a CPU is after
static Fighter *other(Match *m, Fighter *f) { return &m->f[f->target]; }

// running(), standing(), jumpa()...: the character clip goes to a label. Going to
// the label it's already on doesn't restart its animation.
// Going to another label makes that label's clip; going to the label the
// clip is on already changes nothing.
static void setPose(Fighter *f, Pose p) {
	if (f->pose == p) return;
	f->pose = p;
	f->posetime = 0;
	f->loadpending = true;
}

// The frame scripts and sounds of a pose's clip as it enters frame t: a
// projectile, a sound.
static void poseEvents(Match *m, Fighter *f, int t) {
	for (int i = 0; i < f->gfx->spawn_count; i++) {
		const ShotSpawn *sp = &f->gfx->spawns[i];
		if (sp->pose == f->pose && sp->frame == t) spawnShot(m, f, sp);
	}
	for (int i = 0; i < f->gfx->sound_count; i++) {
		const PoseSound *ps = &f->gfx->sounds[i];
		if (ps->pose == f->pose && ps->frame == t) f->voices |= 1u << ps->sound;
	}
}

// The onClipEvent(load) of a pose's clip: Pikachu's Skull Bash sets the
// player's speed by its facing, Fox's attackdown its jump, Kirby's change
// makes it fade in. It runs once the code that made the clip is done: after
// the player's code for this frame. So do its first frame's scripts.
static void clipLoad(Match *m, Fighter *f) {
	if (!f->loadpending) return;
	f->loadpending = false;
	if (!f->gfx) return;
	const Anim *a = &f->gfx->poses[f->pose];
	if (a->load == LOAD_SPEED) f->speed = f->facingright ? a->value : -a->value;
	if (a->load == LOAD_JUMP) f->jump = a->value;
	if (a->load == LOAD_FADE) { f->alpha = a->value; f->fading = true; }
	poseEvents(m, f, 0);
}

// Turning: the original moves the player clip by its width (_x += _width
// to the left, _x -= _width to the right), then mirrors it around its origin.
// The feet are -originx from the origin, so they move by _width + 2 originx.
// _width is the clip's bounds with the pose just set (it's measured after
// running() / jumpa()).
static void face(Match *m, Fighter *f, bool right) {
	if (f->facingright == right) return;
	if (f->gfx) {
		float w = fighterBody(f).w, d = w + 2 * f->gfx->originx * f->scale;
		f->clipx += right ? -w : w;
		f->x += right ? -d : d;
	}
	f->events |= FEV_TURN;
	f->stats.turns++;
	f->facingright = right;
	itemsTurn(m, f);
}

// --- death ---

static void checkPoints(Match *m, Fighter *f) {
	f->jumps = 0;
	f->deaths++;
	f->points--;
	if (f->lasthit > 0) {
		m->f[f->lasthit - 1].kills++;
		m->f[f->lasthit - 1].points++;
	} else {
		f->suicides++;
	}
	if (!m->uselives) {
		if (f->lasthit > 0) m->f[f->lasthit - 1].score = 1; // "scoreplus"
		f->score = 33; // "scoreminus"
	}
	if (m->uselives && f->lives <= 0) {
		f->dead = true;
		if (f->index == 0) f->y += 200; // the stage goes 200 up, and stays there
		f->events |= FEV_DEFEAT;
	}
	f->lasthit = 0;
}

// Measured from the ground's _x, _y and _width (player 1's code: "this", the
// same clip). Back over the stage, invisible and fading in: player 2 over its
// middle, 400 above the ground's _y. For player 1 the stage is moved: its middle
// under the player after the sides, at 225 (wherever the player is, near 350)
// after the top and the bottom; the ground's _y at 400, or 400 under the
// player after the bottom.
static void checkdeath(Match *m, Fighter *f) {
	if (f->health > f->maxdamage) f->maxdamage = f->health;
	const Stage *s = m->stage;
	float w = s->grounds[0].w, x = holderX(f), y = topOf(f);
	char side = 0;
	if (y > s->y + s->bottombounds) side = 'b';
	// (not in the original: there, two or three jumps right after
	// coming back, 200 under the top on most stages, are another KO)
	else if (y < s->y - s->topbounds && !f->back) side = 't';
	else if (x < s->x - s->leftbounds) side = 'l';
	else if (x > w + s->x + s->rightbounds) side = 'r';
	if (!side || f->fading || (m->safe && f->index == 0)) return;
	f->death_side = side;
	f->fading = true;
	f->back = true;
	f->alpha = 0;
	x = s->x + w / 2;
	if (m->overrange && f->index == 0) x = s->rangex + s->rangew / 2;
	y = s->y - 400;
	if (f->index == 0) {
		if (side == 't' || side == 'b') x += f->clipx - 225;
		if (side != 'b') y = s->y - (400 - f->clipy);
	}
	itemsDrop(m, f);
	placeHolder(f, x, y);
	f->jump = 0;
	f->speed = 0;
	f->lives--;
	if (!m->keephealth) f->health = m->respawn; // _root.healthreset
	f->events |= FEV_DEATH;
	checkPoints(m, f);
}

static void setalpha(Match *m, Fighter *f) {
	itemsCheck(m, f);
	if (f->alpha < 100) f->alpha += 2;
	else f->fading = false;
}

// --- getting hit ---

static void hit(Fighter *f) {
	f->back = false;
	if (!f->hurt) {
		f->events |= FEV_HURT;
		f->stats.hurts++;
		setPose(f, POSE_HURT);
		// Math.round(Math.random()*(5-1))+1: punch1 to punch5
		f->punch = (int)lroundf(ssfRandom() * 4) + 1;
		f->hurtdelay = 0;
		f->attacking = false;
		f->ducking = false;
		f->rev = false;
		f->rolling = false;
		f->move = MOVE_NONE;
		char d = f->hitdirection;
		if (!f->onground) {
			if (d == 'l') { f->speed = -3; f->jump = -1; }
			else if (d == 'r') { f->speed = 3; f->jump = -1; }
			else if (d == 'u') f->jump = -1; // (the speed is kept, and multiplied)
			else if (d == 'd') f->jump = 1;
		} else {
			if (d == 'l') { f->speed = -3; f->jump = -1; }
			else if (d == 'r') { f->speed = 3; f->jump = -1; }
			else if (d) f->jump = -1;
			f->onground = false;
			f->jumping = true;
		}
		float k = f->health / f->healthdivision;
		f->speed *= k * f->knockback;
		f->jump *= k * f->knockup;
		f->y += f->jump;
	}
	f->hurt = true;
}

static void checkhurt(Fighter *f) {
	f->hurtdelay++;
	if (f->hurtdelay >= f->st->recoveryrate && f->hurt) {
		f->hurt = false;
		if (!f->onground) setPose(f, POSE_JUMP);
		else if (f->speed != 0) setPose(f, POSE_RUN);
		else setPose(f, POSE_STAND);
	}
}

// Every frame the other's attack box touches the player adds its damage (not
// only the first), as in the original.
static void takeHit(Match *m, Fighter *f, Fighter *o) {
	f->health = (int)lroundf((float)(f->health + o->damage));
	f->lasthit = o->index + 1;
	f->taken += o->damage;
	o->given += o->damage;
	o->stats.hits++;
	if (o->damage == o->st->air) {
		// (any attack doing the attacker's "air" damage counts as an up or down
		// attack: Pikachu's smash too.) Player 1's code tests the attacker
		// against the stage's top ("this" is the stage clip there), the others'
		// against the player.
		float ref = f->index == 0 ? m->stage->y : topOf(f);
		f->hitdirection = topOf(o) < ref ? 'd' : 'u';
	} else {
		f->hitdirection = o->facingright ? 'r' : 'l';
	}
	hit(f);
}

// player1.player1.hitTest(player2.player2.attackbox), then
// player1.player1.hitTest(p2attackbox) (its projectile): the same damage,
// whatever the attacker's "damage" is then
void fighterHurt(Match *m, Fighter *f, int damage, int player, char direction) {
	f->health += damage;
	f->lasthit = player;
	f->taken += damage;
	if (player) { m->f[player - 1].given += damage; m->f[player - 1].stats.hits++; }
	f->hitdirection = direction;
	hit(f);
}

static void checkhit(Match *m, Fighter *f) {
	if (f->fading) return;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		Fighter *o = &m->f[i];
		Box b;
		// (p1hurt...: not from the same team)
		if (i == f->index || !o->exist || sameTeam(m, i, f->index)) continue;
		if (fighterAttackBox(o, &b) && boxHit(fighterBody(f), b)) takeHit(m, f, o);
		if (fighterShotBox(o, &b) && boxHit(fighterBody(f), b)) takeHit(m, f, o);
	}
	if (f->index == 0) levelHit(m, f);
	itemsHit(m, f);
}

// --- ground ---

// player 2's code stands up even while attacking
// (Classic's and Adventure's player 1 stands lower: its "newone" is 30)
static void land(Fighter *f, float top) {
	f->back = false;
	if (f->jumping && !f->hurt) {
		if (!f->attacking || f->index > 0) setPose(f, POSE_STAND);
		if (f->health >= 300 && f->lasthit > 0) { f->events |= FEV_CROWD; f->stats.crowds++; }
	}
	f->onground = true;
	f->jumping = false;
	f->jump = 0;
	f->lasthit = 0;
	f->jumps = 0;
	if (f->hurtdelay >= f->st->recoveryrate && f->hurt) f->hurt = false;
	f->y = top;
	if (f->newone != NEWONE || f->scale != 1) f->y = top - f->newone + NEWONE * f->scale;
}

static void checkground(Match *m, Fighter *f) {
	const Stage *s = m->stage;
	Box ft = feet(f);
	// (only player 1's code tests onground)
	if (f->falling && (!f->onground || f->index > 0)) {
		bool landed = false;
		for (int i = 0; i < s->ground_count && !landed; i++)
			if (boxHit(s->grounds[i], ft) && topOf(f) < s->grounds[i].y) {
				f->falldown = false;
				land(f, s->grounds[i].y);
				landed = true;
			}
		for (int i = 0; i < s->platform_count && !landed; i++)
			if (boxHit(s->platforms[i], ft) && topOf(f) + 15 < s->platforms[i].y && !f->falldown) {
				land(f, s->platforms[i].y);
				landed = true;
			}
	}
	ft = feet(f);
	bool touching = false;
	for (int i = 0; i < s->ground_count; i++) touching |= boxHit(s->grounds[i], ft);
	for (int i = 0; i < s->platform_count; i++) touching |= boxHit(s->platforms[i], ft);
	if (!touching) {
		f->onground = false;
		f->jumping = true;
	}
}

// Walls and the grounds' undersides: ground.hitTest(player), from each ground's
// _x, _y and _width. Player 1's code looks 30 px lower, and tests the right
// side of ground2 and ground3 only past it; players 3's and 4's only in the air.
static void watchGround(Match *m, Fighter *f) {
	const Stage *s = m->stage;
	bool p1 = f->index == 0;
	if (f->index > 1 && f->onground) return;
	for (int i = 0; i < s->ground_count; i++) {
		const Box *g = &s->grounds[i];
		float x = holderX(f), y = topOf(f), low = y + (p1 ? 30 : 0);
		if (!boxHit(*g, fighterBody(f))) continue;
		if (x < g->x && low > g->y && f->speed > 0) f->speed = 0;
		else if (x > g->x + (p1 && i > 0 ? g->w : 0) && low > g->y && f->speed < 0) f->speed = 0;
		else if (x > g->x && x < g->x + g->w + 75 && y > g->y && f->jump < 0) f->jump = 0;
	}
}

// dropping through a platform: down held half a second
static void checkFall(Match *m, Fighter *f) {
	const Stage *s = m->stage;
	Fighter *o = other(m, f);
	if (!f->cpu ? (f->pad.down && f->onground) : f->onground) f->downcount += 1 / 30.0f;
	else f->downcount = 0;
	for (int i = 0; i < s->platform_count; i++) {
		bool on = boxHit(s->platforms[i], fighterBody(f)); // the whole player's
		if (on && f->onground && f->downcount > .5f && (!f->cpu || o->y > f->y)) {
			f->downcount = 0;
			f->onground = false;
			f->falling = true;
			f->jumping = true;
			f->falldown = true;
			f->jump = 15;
		}
		if (f->cpu && f->falldown && !on) f->falldown = false;
	}
}

// --- moving ---

// goright() / goright2() (cliff: false), and checkcliff()'s version (cliff: true)
static void moveRight(Match *m, Fighter *f, float turnback, bool cliff) {
	if (!f->movingright && !f->jumping) {
		if (!f->facingright && !cliff) setPose(f, POSE_RUN);
		face(m, f, true);
		if (f->speed < -10 && f->onground) { f->speed += turnback; f->voices |= 1 << VOICE_TURN; }
		if (cliff || f->vulnerable) setPose(f, POSE_RUN);
	} else if (!f->movingright && f->jumping && (!cliff || !f->hurt)) {
		if (!f->facingright && !cliff) setPose(f, POSE_JUMP);
		face(m, f, true);
		if (!cliff && f->speed < -10 && f->onground) { f->speed += 8; f->voices |= 1 << VOICE_TURN; }
	}
	if (f->onground && (cliff || f->vulnerable)) setPose(f, POSE_RUN);
	f->x += f->speed;
	f->speed += f->st->speedup;
	f->movingright = true;
	f->movingleft = false;
}

static void moveLeft(Match *m, Fighter *f, float turnback, bool cliff) {
	if (!f->movingleft && !f->jumping) {
		if (f->facingright && !cliff) setPose(f, POSE_RUN);
		face(m, f, false);
		if (f->speed > 10 && f->onground) { f->speed -= turnback; f->voices |= 1 << VOICE_TURN; }
		if (cliff || f->vulnerable) setPose(f, POSE_RUN);
	} else if (!f->movingleft && f->jumping && (!cliff || !f->hurt)) {
		if (f->facingright && !cliff) setPose(f, POSE_JUMP);
		face(m, f, false);
		if (!cliff && f->speed > 10 && f->onground) { f->speed -= 8; f->voices |= 1 << VOICE_TURN; }
	}
	if (f->onground && (cliff || f->vulnerable)) setPose(f, POSE_RUN);
	f->x += f->speed;
	f->speed -= f->st->speedup;
	f->movingleft = true;
	f->movingright = false;
}

static void goright(Match *m, Fighter *f) {
	const PadState *p = &f->pad;
	if (p->right && !f->disable && f->speed < f->st->maxmove && !f->ducking && !f->rev && !f->rolling && !f->hurt && !p->left)
		moveRight(m, f, f->st->turnaround, false);
	else
		f->movingright = false;
}

static void goleft(Match *m, Fighter *f) {
	const PadState *p = &f->pad;
	if (p->left && !f->disable && f->speed > -f->st->maxmove && !f->ducking && !f->rev && !f->rolling && !f->hurt && !p->right)
		moveLeft(m, f, f->st->turnaround, false);
	else
		f->movingleft = false;
}

static float dist(const Fighter *a, const Fighter *b) {
	float dx = holderX(a) - holderX(b), dy = topOf(a) - topOf(b);
	return sqrtf(dx * dx + dy * dy);
}

static void goright2(Match *m, Fighter *f) {
	Fighter *o = other(m, f);
	f->runwait++;
	if (f->runwait > 60) { f->runwait = 0; f->temprun = ssfRandom(); }
	if (holderX(o) >= holderX(f) && f->speed < f->st->maxmove && !f->hurt && !f->rolling && !f->cliff
			&& f->temprun < cpu_levels[f->level].followchance)
		moveRight(m, f, 8, false);
	else
		f->movingright = false;
}

static void goleft2(Match *m, Fighter *f) {
	Fighter *o = other(m, f);
	if (f->runwait > 60) { f->runwait = 0; f->temprun = ssfRandom(); }
	// (only this side stops at attackrange)
	if (holderX(o) < holderX(f) && dist(f, o) > cpu_levels[f->level].attackrange && f->speed > -f->st->maxmove
			&& !f->hurt && !f->rolling && !f->cliff && f->temprun < cpu_levels[f->level].followchance)
		moveLeft(m, f, 8, false);
	else
		f->movingleft = false;
}

static void player1slow(Fighter *f) {
	if (!f->movingright && !f->movingleft && f->speed > 0 && !f->cliff) {
		f->x += f->speed;
		f->speed -= f->st->speeddown;
	} else if (!f->movingright && !f->movingleft && f->speed < 0 && !f->cliff) {
		f->x += f->speed;
		f->speed += f->st->speeddown;
	}
}

static void checkspeed(Fighter *f) {
	if (f->speed > -1 && f->speed < 1 && !f->movingleft && !f->movingright) {
		f->rolling = false;
		if (!f->cpu || !f->cliff) f->speed = 0;
	}
}

// --- jumping ---

static void startJump(Fighter *f, float j) {
	f->jumps++;
	f->jumpdelay = 0;
	f->rev = false;
	f->rolling = false;
	f->ducking = false;
	f->events |= FEV_JUMP;
	f->stats.jumps++;
	f->voices |= 1 << VOICE_JUMP;
	setPose(f, POSE_JUMP);
	f->damage = f->st->jumpdamage;
	f->jumping = true;
	f->jump = j;
	f->y += f->jump;
	f->onground = false;
}

static void fallStep(Fighter *f) {
	f->y += f->jump;
	if (f->jump < 25) f->jump++;
}

static void player1jump(Fighter *f) {
	const PadState *p = &f->pad;
	if (f->jump > 22) f->falldown = false;
	f->jumpdelay++;
	if (p->space && f->onground && f->ducking && !f->hurt && !f->disable) {
		// down + jump on the ground: maxjump + 5 (falling isn't reset here)
		startJump(f, f->st->maxjump + 5);
	} else if (p->space && !f->hurt && f->jumps < f->st->jumptimes && f->jumpdelay > 15 && !f->disable) {
		f->falling = false;
		startJump(f, f->st->maxjump);
	} else if (f->jumping && !f->onground && !f->disable) {
		fallStep(f);
	}
	if (!f->falling && f->jump >= 0) f->falling = true;
}

static void player1jump2(Match *m, Fighter *f) {
	Fighter *o = other(m, f);
	const CpuLevel *lv = &cpu_levels[f->level];
	f->jumpdelay++;
	// (the original's distance test is Math.pow() with one argument: always true)
	float height = fighterBody(f).h; // _parent.player1._height
	if (o->y < f->y - height - 40 && f->onground && !f->hurt && ssfRandom() < lv->jumpchance
			&& f->jumpdelay > 15 && o->onground) {
		f->falling = false;
		startJump(f, f->st->maxjump);
	} else if (o->y < f->y - (height - 40) && !f->hurt && ssfRandom() < lv->jumpchance && f->jumps < 2
			&& f->jumpdelay > 15 && o->onground) {
		f->falling = false;
		startJump(f, f->st->maxjump);
	} else if (f->cliff && !f->onground && !f->hurt && f->jumps < 2 && f->jumpdelay > 15
			&& topOf(f) > m->stage->y) {
		f->falling = false;
		startJump(f, f->st->maxjump);
	} else if (f->jumping && !f->onground) {
		fallStep(f);
	}
	if (!f->falling && f->jump >= 0) f->falling = true;
}

// --- attacks ---

static void attack(Fighter *f, Move mv, int damage);

static void startAttack(Fighter *f, Move mv, int damage) {
	f->attacktype = mv == MOVE_UP ? LABEL_UP : mv == MOVE_DOWN ? LABEL_DOWN : LABEL_NORMAL;
	if (f->holding < 0) attack(f, mv, damage); // else the item is used: itemsCheck()
}

static void attack(Fighter *f, Move mv, int damage) {
	static const Pose poses[] = {
		[MOVE_NORMAL] = POSE_ATTACK_NORMAL, [MOVE_FORWARD] = POSE_ATTACK_FORWARD,
		[MOVE_UP] = POSE_ATTACK_UP, [MOVE_DOWN] = POSE_ATTACK_DOWN,
	};
	f->vulnerable = false;
	setPose(f, poses[mv]);
	f->attacking = true;
	f->attackdelay = 0;
	f->damage = damage;
	f->move = mv;
	f->stats.attacks++;
	if (mv == MOVE_NORMAL) f->stats.normals++;
	else if (mv == MOVE_FORWARD) f->stats.smashes++;
	if (mv == MOVE_UP || mv == MOVE_DOWN || (!f->cpu && !f->onground)) f->stats.airs++;
	f->speed *= f->st->slow;
	f->events |= FEV_ATTACK;
	static const int voice[] = {
		[MOVE_NORMAL] = VOICE_NORMAL, [MOVE_FORWARD] = VOICE_FORWARD, [MOVE_UP] = VOICE_UP, [MOVE_DOWN] = VOICE_DOWN,
	};
	f->voices |= 1 << voice[mv];
}

static void attackTail(Fighter *f) {
	const CharStats *st = f->st;
	if (f->attacking) {
		if (f->facingright && f->speed < 10) f->speed += st->attackboost;
		else if (!f->facingright && f->speed > -10) f->speed -= st->attackboost;
	}
	if (f->attackdelay > st->attacklength) {
		f->vulnerable = true;
		f->attacking = false;
	}
	if (!f->onground && f->attackdelay == st->attacklength) setPose(f, POSE_JUMP);
	if (f->onground && f->attackdelay == st->attacklength) {
		f->attacking = false;
		setPose(f, POSE_STAND);
	}
	if (!f->attacking) f->move = MOVE_NONE;
}

static void checkattack(Fighter *f) {
	const PadState *p = &f->pad;
	const CharStats *st = f->st;
	f->attackdelay++;
	if (f->hurt) return;
	bool ready = f->attackdelay > st->attackspace && p->control && !f->ducking && !f->rev && !f->rolling;
	if (ready && p->right && f->facingright) startAttack(f, MOVE_FORWARD, st->smash);
	else if (ready && p->left && !f->facingright) startAttack(f, MOVE_FORWARD, st->smash);
	else if (ready && p->up) startAttack(f, MOVE_UP, st->air);
	else if (ready && p->down && !f->onground) startAttack(f, MOVE_DOWN, st->air);
	else if (ready) startAttack(f, MOVE_NORMAL, st->normal);
	attackTail(f);
}

static void checkattack2(Match *m, Fighter *f, float *tempdistance) {
	Fighter *o = other(m, f);
	const CharStats *st = f->st;
	f->attackdelay++;
	float tempattack = ssfRandom();
	float d = dist(f, o);
	*tempdistance = d;
	if (f->hurt) return;
	if (tempattack <= cpu_levels[f->level].chanceattack) {
		bool ready = f->attackdelay > st->attackspace && !f->ducking && !f->rev && !f->rolling;
		float dy = fabsf(topOf(o) - topOf(f));
		if (ready && !f->onground && dy < 20 && o->jump > 3 && topOf(f) < topOf(o))
			startAttack(f, MOVE_DOWN, st->air);
		else if (ready && f->facingright && holderX(o) > holderX(f) && d < 80 && d > 20)
			startAttack(f, MOVE_FORWARD, st->smash);
		else if (ready && !f->facingright && holderX(o) < holderX(f) && d < 20) // (not mirrored in the original)
			startAttack(f, MOVE_FORWARD, st->smash);
		else if (ready && dy < 20 && o->jump < -1 && topOf(f) > topOf(o))
			startAttack(f, MOVE_UP, st->air);
		else if (ready && !m->noneutral && d < 40 && d > 20 && f->facingright && holderX(f) < holderX(o))
			startAttack(f, MOVE_NORMAL, st->normal);
		else if (ready && !m->noneutral && d < 40 && d > 20 && !f->facingright && holderX(f) > holderX(o))
			startAttack(f, MOVE_NORMAL, st->normal);
	}
	attackTail(f);
}

// down + attack on the ground: a dash (revspeed) or an attack in place
static void revAttack(Fighter *f, bool needdown) {
	const CharStats *st = f->st;
	f->damage = st->revdamage;
	if (st->revspeed != 0) {
		if (!f->rolling) f->stats.dashes++;
		if (!f->rev) setPose(f, POSE_ROLL);
		f->speed = f->facingright ? st->revspeed : -st->revspeed;
		f->rolling = true;
		f->move = MOVE_REV;
		f->events |= FEV_ATTACK;
		f->voices |= 1 << VOICE_SHOOT;
	} else if (f->attackdelay > st->attackspace && !f->attacking && (!needdown || f->pad.down)) {
		f->attacking = true;
		f->attackdelay = 0;
		f->stats.attacks++;
		f->move = MOVE_REV;
		f->events |= FEV_ATTACK;
		f->voices |= 1 << VOICE_SHOOT;
		setPose(f, POSE_ROLL);
	}
	f->rev = false;
	f->ducking = false;
}

static void checkduck(Match *m, Fighter *f) {
	const PadState *p = &f->pad;
	if (!f->onground || f->hurt || f->rolling) return;
	if (p->down && !f->ducking) {
		f->ducking = true;
		f->stats.crouches++;
		if (!f->attacking) setPose(f, POSE_DUCK);
	}
	if (!p->down && f->ducking && !p->control && !f->rev) f->ducking = false;
	if (f->ducking && p->control) {
		if (!f->rev && f->st->revspeed != 0) setPose(f, POSE_ROLL);
		f->rev = true;
	}
	if (f->rev) {
		if (f->st->revspeed != 0) {
			f->speed = f->facingright ? f->st->revspeed : -f->st->revspeed;
			watchGround(m, f);
		}
		revAttack(f, true);
	}
}

static void checkduck2(Match *m, Fighter *f, float tempdistance) {
	Fighter *o = other(m, f);
	float tempattack2 = ssfRandom();
	float tempdistance2 = dist(f, o);
	if (f->onground && !f->hurt && tempattack2 < cpu_levels[f->level].revchance && tempdistance > 50
			&& tempdistance2 < 150 && !f->rolling) {
		f->ducking = true;
		f->stats.crouches++;
		if (!f->attacking) setPose(f, POSE_DUCK);
		revAttack(f, false);
	}
}

// the CPU heading back to the stage
static void checkcliff(Match *m, Fighter *f) {
	const Stage *s = m->stage;
	const CharStats *st = f->st;
	float px = holderX(f); // playerx = _parent.player1._x
	bool canattack = f->attackdelay > st->attackspace && !f->ducking && !f->rev && !f->rolling && st->attackboost > 0;
	if (px < s->rangex + 50 && !f->hurt && !f->onground) {
		f->cliff = true;
		if (canattack && f->facingright) {
			attack(f, MOVE_FORWARD, st->smash);
			f->speed /= st->slow; // (no slowdown here)
			f->speed += st->attackboost;
		}
		moveRight(m, f, 8, true);
	} else if (px > s->rangex + s->rangew - 50 && !f->onground) {
		f->cliff = true;
		if (canattack && !f->facingright) {
			attack(f, MOVE_FORWARD, st->smash);
			f->speed /= st->slow;
			f->speed -= st->attackboost;
		}
		moveLeft(m, f, 8, true);
	} else if (fabsf(px - s->rangex + 50) < 50 && !f->hurt && f->onground) {
		// (these two are the original's tests as written: they rarely match)
		f->cliff = true;
		moveRight(m, f, 8, true);
	} else if (fabsf(px - s->rangex + s->rangew - 50) < 50 && f->onground && !f->hurt) {
		f->cliff = true;
		moveLeft(m, f, 8, true);
	} else {
		f->cliff = false;
	}
}

// --- poses ---

// standing() when nothing is going on
static void checkifmoving(Fighter *f) {
	if (f->speed == 0 && !f->jumping && !f->movingright && !f->movingleft && !f->rolling
			&& !f->attacking && !f->ducking && !f->rev && f->pose != POSE_STAND)
		setPose(f, POSE_STAND);
}

// The animation moves on a frame; some end with _parent.gotoAndPlay("falling").
// A frame script attaching a projectile runs as the pose's clip enters that frame.
static void advancePose(Match *m, Fighter *f) {
	f->posetime++;
	if (!f->gfx) return;
	int n = animLength(f->gfx, f->pose);
	AnimEnd end = f->gfx->poses[f->pose].end;
	if (f->posetime >= n && (end == ANIM_FALL || (end == ANIM_FALL_IN_AIR && !f->onground)))
		setPose(f, POSE_FALL);
	int t = end == ANIM_LOOP && n ? f->posetime % n : f->posetime;
	poseEvents(m, f, t);
	// Zelda and Sheik, Kirby and Meta Knight: attachMovie("<character>",
	// "player1") over the clip, and the new character's settings
	const CharStats *who = &chars[f->ch];
	if (who->becomes >= 0 && f->pose == (Pose)who->becomespose && f->posetime == who->becomesframe) {
		f->ch = who->becomes;
		f->st = &chars[f->ch];
		f->gfx = charGfx(f->st->id);
		if (f->gfx && f->gfx->life >= 0) f->icon = f->gfx;
		f->healthdivision = f->st->becomedivision;
		f->pose = POSE_STAND;
		f->posetime = 0;
	}
}

// The enterFrame of the box of Link's attackdown: falling on the other
// player sends him back up.
static void bounce(Match *m, Fighter *f) {
	Box b;
	if (!f->gfx || !f->gfx->bounce || f->pose != POSE_ATTACK_DOWN || f->jump <= 0 || !fighterAttackBox(f, &b)) return;
	for (int i = 0; i < MAX_PLAYERS; i++)
		if (i != f->index && !m->f[i].dead && boxHit(b, fighterBody(&m->f[i]))) f->jump = f->index == 0 ? -6 : -8;
}

// --- a frame ---

static void stepHuman(Match *m, Fighter *f) {
	checkdeath(m, f);
	setalpha(m, f);
	checkhit(m, f);
	checkhurt(f);
	checkifmoving(f);
	checkattack(f);
	checkground(m, f);
	checkFall(m, f);
	player1jump(f);
	watchGround(m, f);
	goright(m, f);
	goleft(m, f);
	checkduck(m, f);
	player1slow(f);
	checkspeed(f);
}

// getDistances(), attackwho(): the nearest of the others, by the original's
// distance (|dx + dy|), if it's nearer than all the rest; else the first one
// left
static void attackwho(Match *m, Fighter *f) {
	float d[MAX_PLAYERS];
	int first = -1, any = -1;
	bool foe[MAX_PLAYERS];
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *o = &m->f[i];
		foe[i] = i != f->index && !sameTeam(m, i, f->index);
		d[i] = o->exist ? fabsf(holderX(f) - holderX(o) + topOf(f) - topOf(o)) : 999999;
		if (foe[i] && o->exist && any < 0) any = i;
		if (foe[i] && !o->dead && first < 0) first = i;
	}
	for (int i = 0; i < MAX_PLAYERS; i++) {
		if (!foe[i] || m->f[i].dead) continue;
		bool nearest = true;
		for (int k = 0; k < MAX_PLAYERS; k++)
			if (k != i && foe[k] && d[k] <= d[i]) nearest = false;
		if (nearest) { f->target = i; return; }
	}
	f->target = first >= 0 ? first : any >= 0 ? any : f->index == 0;
}

static void stepCpu(Match *m, Fighter *f) {
	attackwho(m, f);
	float tempdistance = 0;
	checkdeath(m, f);
	setalpha(m, f);
	checkcliff(m, f);
	checkhurt(f);
	checkhit(m, f);
	watchGround(m, f);
	checkattack2(m, f, &tempdistance);
	checkduck2(m, f, tempdistance);
	checkFall(m, f);
	player1jump2(m, f);
	goright2(m, f);
	goleft2(m, f);
	checkground(m, f);
	checkifmoving(f);
	player1slow(f);
	checkspeed(f);
}

// Clock_mc: 3 hundredths a frame (100 / 30, rounded every time)
static void stepClock(Match *m) {
	m->beep = false;
	if (!m->timer || m->timeup) return;
	if (m->countup) { // addmil(), addsec()
		m->hundredths += 3;
		if (m->hundredths >= 99) { m->hundredths = 0; m->seconds++; m->totalseconds++; }
		if (m->seconds > 59) { m->seconds = 0; m->minutes++; }
		return;
	}
	if (!m->clockon) { m->timeup = true; return; }
	m->hundredths = m->hundredths > 3 ? m->hundredths - 3 : 0;
	if (m->hundredths > 20 && m->hundredths < 24 && m->seconds < 11 && m->minutes == 0) m->beep = true;
	m->clockon = m->hundredths || m->seconds || m->minutes;
	if (m->hundredths == 0) { m->hundredths = 99; m->seconds--; }
	if (m->seconds < 0) { m->seconds = 59; if (m->minutes > 0) m->minutes--; }
	if (!m->clockon) m->hundredths = m->seconds = m->minutes = 0;
}

void matchStep(Match *m) {
	m->itemsounds = 0;
	stepClock(m);
	levelBefore(m);
	if (m->itemchance > 0) itemsAppear(m);
	for (int i = 0; i < MAX_PLAYERS; i++) advanceShot(&m->f[i]);
	for (int i = 0; i < MAX_PLAYERS; i++) {
		Fighter *f = &m->f[i];
		f->events = 0;
		f->voices = 0;
		f->punch = 0;
		if (f->score) f->score = f->score % 32 ? f->score + 1 : 0;
		if (f->dead) continue;
		advancePose(m, f);
		if (f->cpu) stepCpu(m, f);
		else stepHuman(m, f);
		clipLoad(m, f);
		bounce(m, f);
	}
	itemsStep(m);
	levelStep(m);
}

void matchView(const Match *m, float *dx, float *dy) {
	const Fighter *f = &m->f[0];
	*dx = f->clipx - holderX(f);
	*dy = f->clipy - topOf(f);
}

void matchClip(const Match *m, int i, float *x, float *y) {
	matchView(m, x, y);
	*x += holderX(&m->f[i]);
	*y += topOf(&m->f[i]);
}

const char *const game_names[GAME_COUNT] = {
	"Free For All", "2 on 2", "2 on 2", "1 on 3", "1 on 3", "1 on 3", "2 VS 1 VS 1", "1 VS 1 VS 2",
};

const signed char game_teams[GAME_COUNT][MAX_PLAYERS] = {
	{0, 1, 2, 3}, {0, 0, 1, 1}, {0, 1, 0, 1}, {0, 1, 1, 1}, {1, 0, 1, 1}, {1, 1, 0, 1}, {0, 0, 1, 2}, {1, 2, 0, 0},
};

bool sameTeam(const Match *m, int a, int b) { return game_teams[m->game][a] == game_teams[m->game][b]; }

// checkGame(): the last team with someone left. When the time is up,
// checkStats(): the team with the most lives, or points without lives; the same
// for two is a draw.
int matchWinner(const Match *m) {
	int left = 0, last = WIN_DRAW, best = 0, winner = WIN_DRAW;
	bool two = false;
	for (int t = 0; t < MAX_PLAYERS; t++) {
		int first = -1, score = 0;
		bool alive = false;
		for (int i = 0; i < MAX_PLAYERS; i++) {
			const Fighter *f = &m->f[i];
			if (!f->exist || game_teams[m->game][i] != t) continue;
			if (first < 0) first = i;
			alive |= !f->dead;
			score += m->uselives ? f->lives : f->points;
		}
		if (first < 0) continue;
		if (alive) { left++; last = first; }
		if (winner == WIN_DRAW && !two) { winner = first; best = score; }
		else if (score > best) { winner = first; best = score; two = false; }
		else if (score == best) two = true;
	}
	if (m->timeup) return two ? WIN_DRAW : winner;
	return left <= 1 ? last : -1;
}

void matchStart(Match *m, const MatchSetup *setup) {
	const Stage *s = setup->stage;
	memset(m, 0, sizeof *m);
	m->stage = s;
	m->game = setup->game;
	m->uselives = setup->uselives;
	m->timer = setup->timer;
	m->lives = setup->lives;
	m->respawn = setup->respawn;
	m->names = setup->names;
	m->itemchance = setup->itemchance;
	m->minutes = setup->minutes;
	m->clockon = true;
	m->knockback = m->knockup = setup->knock;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		Fighter *f = &m->f[i];
		int level = setup->p[i].level;
		f->index = i;
		f->target = i == 0;
		f->holding = -1;
		f->exist = setup->p[i].exist;
		f->dead = !f->exist;
		f->ch = f->exist ? setup->p[i].character : 0;
		f->st = setup->crowdstats && i ? &crowd_stats : &chars[f->ch];
		f->scale = setup->p[i].scale ? setup->p[i].scale : 1;
		f->newone = setup->p[i].newone ? setup->p[i].newone : NEWONE;
		f->knockback = f->knockup = setup->p[i].knock ? setup->p[i].knock : setup->knock;
		f->cpu = setup->p[i].cpu;
		f->level = level < 0 ? 0 : level > 9 ? 9 : level;
		f->gfx = charGfx(chars[f->ch].id);
		if (f->gfx && f->gfx->life >= 0) f->icon = f->gfx;
		f->healthdivision = setup->p[i].healthdivision ? setup->p[i].healthdivision : chars[f->ch].healthdivision;
		// Where the players' clips are placed, above the ground: nobody moves
		// during "Ready" (gamestarting), then they fall onto it.
		f->facingright = true;
		placeHolder(f, s->startx[i], s->starty[i]);
		f->clipx = s->startx[i];
		f->clipy = s->starty[i];
		f->jumping = true;
		f->jump = 10; // as the original starts
		f->falling = true;
		f->lives = !f->exist ? 0 : setup->p[i].lives ? setup->p[i].lives : m->lives;
		f->health = f->exist ? m->respawn : 0;
		f->alpha = 100;
		if (f->exist) f->temprun = ssfRandom();
		f->vulnerable = true;
		f->pose = POSE_STAND;
	}
	levelStart(m, setup);
}

// attachMovie() in the player's clip: its place, its fade in and the settings of
// its script stay
void fighterReplace(Match *m, Fighter *f, int character) {
	f->ch = character;
	f->gfx = charGfx(chars[character].id);
	if (f->gfx && f->gfx->life >= 0) f->icon = f->gfx;
	if (!m->crowdstats) f->st = &chars[character];
	f->pose = POSE_STAND;
	f->posetime = 0;
	f->lives = 1;
	f->dead = false;
}

// player2.maxmove... in Multi-Man's frame scripts
const CharStats crowd_stats = {
	.name = "", .id = "", .sound = "", .voice = "", .maxmove = 15, .maxjump = -14, .jumpdamage = 0, .turnaround = 16, .recoveryrate = 8,
	.smash = 3, .normal = 3, .air = 3, .revdamage = 3, .revspeed = 1, .healthdivision = 14, .attackboost = 1, .attackspace = 16, .attacklength = 10,
	.slow = .5f, .speedup = .5f, .speeddown = .9f, .jumptimes = 2, .becomes = -1,
};

void matchInit(Match *m, const Stage *s, int c1, int c2, bool cpu1, bool cpu2, int level1, int level2) {
	MatchSetup setup = {
		.stage = s, .uselives = true, .lives = 3, .minutes = 2, .knock = 1, .names = true,
		.p = { {true, cpu1, c1, level1}, {true, cpu2, c2, level2} },
	};
	matchStart(m, &setup);
}
