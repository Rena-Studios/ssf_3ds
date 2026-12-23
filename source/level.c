// What the single player modes add to a fight: the enemies' scripts, the
// targets, the goals, Multi-Man's next fighters, and checkGame() of each mode.
// The names are the original's.
#include <math.h>
#include <string.h>
#include "fighter.h"
#include "item.h"

// --- Multi-Man's fighters ---

const char *const crowd_ids[28] = {
	"blade", "samus", "mario", "link", "captainfalcon", "fox", "kirby", "knuckles", "megaman", "pikachu", "zelda", "sonic", "tails", "blue",
	"cloud", "crono", "gameandwatch", "inuyasha", "jigglypuff", "lloyd", "luigi", "mewtwo", "mrincredible", "naruto", "shadow", "supersonic",
	"younglink", "zero",
};

static int byNumber(int n) {
	for (int c = 0; c < CHAR_COUNT; c++) if (!strcmp(chars[c].id, crowd_ids[n - 1])) return c;
	return 0;
}

// addPlayer()
int crowdCharacter(int n, unsigned unlocked) {
	if (n > 13 && !(unlocked >> (n - 1) & 1)) n -= 14;
	if (n < 1) n++;
	return byNumber(n);
}

// starting()
int crowdFirst(int n, bool classic) {
	if (n > 13) n -= 15;
	if (n < 1) n++;
	if (n < 1 && !classic) n++;
	return n < 1 ? -1 : byNumber(n);
}

static int randomNumber(void) { return (int)floorf(ssfRandom() * 27 + .5f) + 1; }

static void newPlayers(Match *m) {
	m->newplayer = 0;
	if (m->rule != RULE_CROWD) return;
	// without an end: a new list every six
	if (!m->crowd && m->crowdnext >= 6) {
		if (m->crowdstats) for (int i = 0; i <= 10; i++) m->queue[i] = randomNumber();
		m->crowdnext = 0;
	}
	for (int n = 1; n < MAX_PLAYERS; n++) {
		if (!m->f[n].dead || (m->crowd && m->crowdnext >= m->crowd)) continue;
		fighterReplace(m, &m->f[n], crowdCharacter(m->queue[m->crowdnext++], m->unlocked));
		m->newplayer |= 1 << n;
	}
}

// --- the enemies ---

static float widthOf(Rect r) { return r.x1 - r.x0; }

static Box at(float x, float y, Rect r) {
	Box b = {x + r.x0, y + r.y0, r.x1 - r.x0, r.y1 - r.y0};
	return b;
}

static Rect stanceRect(const Enemy *e) {
	const EnemyKind *k = &enemy_kinds[e->kind];
	return k->stance[e->t % k->stance_count].box;
}

// this.stance: mirrored around its own origin when its _xscale is negative
Box enemyStance(const Enemy *e) {
	const EnemyKind *k = &enemy_kinds[e->kind];
	Rect r = stanceRect(e);
	if (e->flipped) { float x0 = r.x0; r.x0 = -r.x1; r.x1 = -x0; }
	return at(e->x + k->originx, e->y + k->originy, r);
}

static Box unite(Box a, Box b) {
	float x1 = fmaxf(a.x + a.w, b.x + b.w), y1 = fmaxf(a.y + a.h, b.y + b.h);
	a.x = fminf(a.x, b.x);
	a.y = fminf(a.y, b.y);
	a.w = x1 - a.x;
	a.h = y1 - a.y;
	return a;
}

static Box enemyWhole(const Enemy *e) {
	return unite(enemyStance(e), at(e->x, e->y, enemy_kinds[e->kind].attack));
}

static void enemyDies(Match *m, Enemy *e) {
	e->dead = true;
	e->t = 0;
	if (e->kind == ENEMY_KOOPA) m->enemysounds |= 1;
	else if (e->kind == ENEMY_BLUE) m->enemysounds |= 16;
	else if (e->kind == ENEMY_RED) m->enemysounds |= 32;
	else if (e->kind != ENEMY_BILL) m->enemysounds |= 2;
}

static void enemyHit(Match *m, Enemy *e) {
	const EnemyKind *k = &enemy_kinds[e->kind];
	Fighter *p = &m->f[0];
	Box b, s = enemyStance(e);
	if (e->dead || !k->has_stance) return;
	if (boxHit(s, fighterFeet(p)) && fighterTop(p) + fighterBody(p).h < e->y + enemyWhole(e).h / 2 && !p->hurt) {
		enemyDies(m, e);
		p->jump *= -1;
	} else if ((fighterAttackBox(p, &b) && boxHit(s, b)) || (fighterShotBox(p, &b) && boxHit(s, b))) {
		enemyDies(m, e);
	}
	for (int i = 0; i < MAX_ITEMS && !e->dead; i++) {
		const Item *it = &m->items[i];
		if (!it->on || !it->active || !itemAttackBox(it, &b) || !boxHit(s, b)) continue;
		if (it->damage && it->player > 0) m->f[it->player - 1].stats.hits++;
		enemyDies(m, e);
	}
}

static void enemyGround(Match *m, Enemy *e) {
	const EnemyKind *k = &enemy_kinds[e->kind];
	const Stage *s = m->stage;
	if (!k->ground) return;
	// (the original also looks from above first; what's under it decides)
	e->onground = false;
	Box b = enemyStance(e);
	for (int i = 0; i < s->ground_count && k->has_stance; i++) e->onground |= boxHit(s->grounds[i], b);
	for (int i = 0; i < s->platform_count && k->has_stance; i++) e->onground |= boxHit(s->platforms[i], b);
	if (!e->onground) e->y += 8;
}

static void enemyMove(Match *m, Enemy *e) {
	const EnemyKind *k = &enemy_kinds[e->kind];
	const Stage *s = m->stage;
	Fighter *p = &m->f[0];
	Box body = fighterBody(p);
	float px = fighterX(p), py = fighterTop(p);
	// enemymove() (without a stance its tests are all false)
	if (k->has_stance) {
		float w = widthOf(stanceRect(e)), to = px + body.w / 2;
		float mid = e->x + w / 2;
		if (!e->leftstuck && to < mid) e->x -= k->xspeed;
		if (!e->rightstuck && to > e->x + w / 2) e->x += k->xspeed;
	}
	if (!k->ground) {
		if (py + body.h < e->y) e->y -= k->yspeed;
		else if (py > e->y) e->y += k->yspeed;
	}
	enemyHit(m, e);
	// watchGround()
	for (int i = 0; i < s->ground_count && k->ground; i++) {
		const Box *g = &s->grounds[i];
		if (e->y + 30 <= g->y || !boxHit(*g, enemyWhole(e))) continue;
		if (e->x < g->x) e->rightstuck = true;
		else if (e->x > g->x + (i ? g->w : 0)) e->leftstuck = true;
	}
	enemyGround(m, e);
	// checkface()
	if (!k->has_stance) return;
	float w = widthOf(stanceRect(e)), to = px + body.w / 2, mid = e->x + w / 2;
	if (to < mid && e->facingright) {
		e->x += w;
		e->flipped = true;
		e->facingright = false;
		e->rightstuck = false;
	} else if (to > mid && !e->facingright) {
		e->x -= w;
		e->flipped = false;
		e->facingright = true;
		e->leftstuck = false;
	}
}

static void enemiesStep(Match *m) {
	for (int i = 0; i < MAX_ENEMIES; i++) {
		Enemy *e = &m->enemies[i];
		if (!e->on) continue;
		const EnemyKind *k = &enemy_kinds[e->kind];
		e->t++;
		if (e->dead) { if (e->t >= k->dead_count) e->on = false; }
		float dx = e->x - fighterX(&m->f[0]), dy = e->y - fighterTop(&m->f[0]);
		// (one dying still goes after player 1, but its stance is gone)
		if (e->dead) continue;
		if (sqrtf(dx * dx + dy * dy) < k->sight) enemyMove(m, e);
		if (k->always >= 1) enemyHit(m, e);
		if (k->always == 2 && !e->dead) enemyGround(m, e);
	}
}

// --- the targets ---

Box targetBox(const Match *m, int i) {
	const TargetPath *p = &m->targetset->targets[i];
	return at(p->points[m->targets[i].t].x, p->points[m->targets[i].t].y, target_box);
}

static void targetsStep(Match *m) {
	Box b;
	for (int i = 0; i < TARGETS; i++) {
		Target *t = &m->targets[i];
		if (t->broken) {
			if (t->broken < TARGET_FRAMES && ++t->broken == TARGET_FRAMES) m->targetsdown++;
			continue;
		}
		t->t = (t->t + 1) % m->targetset->targets[i].count;
		if ((fighterAttackBox(&m->f[0], &b) && boxHit(targetBox(m, i), b)) || (fighterShotBox(&m->f[0], &b) && boxHit(targetBox(m, i), b))) {
			t->broken = 1;
			m->enemysounds |= 4;
		}
	}
}

// --- the rules ---

void levelStart(Match *m, const MatchSetup *setup) {
	m->rule = setup->rule;
	m->extra = setup->extra;
	m->countup = setup->countup;
	m->overrange = setup->overrange;
	m->noneutral = setup->noneutral;
	m->keephealth = setup->keephealth;
	m->crowdstats = setup->crowdstats;
	m->crowd = setup->crowd;
	m->crowdnext = 3;
	m->unlocked = setup->unlocked;
	m->targetset = setup->targets;
	memcpy(m->queue, setup->queue, sizeof m->queue);
	const Level *l = m->extra;
	for (int i = 0; l && i < l->enemy_count && i < MAX_ENEMIES; i++) {
		Enemy *e = &m->enemies[i];
		e->on = e->facingright = true;
		e->kind = l->enemies[i].kind;
		e->flipped = enemy_kinds[e->kind].flipped;
		e->x = l->enemies[i].x;
		e->y = l->enemies[i].y;
	}
	handsStart(m, setup);
}

void levelBefore(Match *m) {
	m->enemysounds = 0;
	m->handsounds = 0;
	newPlayers(m);
}

static bool foesOut(const Match *m) {
	for (int i = 1; i < MAX_PLAYERS; i++) if (!m->f[i].dead && !sameTeam(m, 0, i)) return false;
	return true;
}

void levelStep(Match *m) {
	if (m->rule == RULE_VS) return;
	Fighter *p = &m->f[0];
	const Level *l = m->extra;
	enemiesStep(m);
	handsStep(m);
	if (m->targetset) targetsStep(m);
	if (l && l->pushes) {
		if (fighterX(p) > l->pushright) p->speed = -5;
		if (fighterX(p) < l->pushleft) p->speed = 5;
	}
	if (l && l->has_life && !m->lifegot) {
		m->lifetime = boxHit(l->lifebox, fighterBody(p)) && p->onground ? m->lifetime + 1 / 30.0f : 0;
		if (m->lifetime >= 5) { m->lifegot = true; p->lives++; m->enemysounds |= 8; }
	}
	if (m->won || m->lost) return;
	switch (m->rule) {
	case RULE_KO:
		if (foesOut(m)) m->won = true;
		else if (p->dead) m->lost = true;
		break;
	case RULE_KO_SLOW:
		if (foesOut(m)) m->won = true;
		else if (p->dead && m->f[2].dead && m->f[3].dead) m->lost = true;
		break;
	case RULE_GOAL:
	case RULE_WAITING:
		if (m->rule == RULE_WAITING && p->dead) { p->dead = false; p->lives = 1; }
		if (l->goal == GOAL_FEET ? boxHit(l->goalbox, fighterFeet(p)) && p->onground : boxHit(l->goalbox, fighterBody(p))) m->won = true;
		else if (p->dead) m->lost = true;
		break;
	case RULE_TARGETS: if (m->targetsdown >= TARGETS) m->won = true; break;
	case RULE_HANDS: if (p->dead && !m->hands[m->hands[1].exist || m->hands[1].dead].dead) m->lost = true; break;
	case RULE_CROWD:
		if (m->crowd && foesOut(m) && m->crowdnext >= m->crowd) m->won = true;
		else if (p->dead) m->lost = true;
		break;
	default: break;
	}
	if (m->timeup && !m->won && m->rule != RULE_TRAINING) {
		if (m->rule == RULE_CROWD) m->won = true;
		else m->lost = true;
	}
}

void levelHit(Match *m, Fighter *f) {
	Box b;
	for (int i = 0; i < MAX_ENEMIES; i++) {
		const Enemy *e = &m->enemies[i];
		if (!e->on || e->dead) continue;
		const EnemyKind *k = &enemy_kinds[e->kind];
		if (boxHit(fighterBody(f), at(e->x, e->y, k->attack))) fighterHurt(m, f, k->damage, 0, e->facingright ? 'r' : 'l');
	}
	// (the hands face nowhere: the hit doesn't push)
	for (int i = 0; i < 2; i++)
		if (m->hands[i].exist && !m->hands[i].dead && handAttackBox(&m->hands[i], i, &b) && boxHit(fighterBody(f), b))
			fighterHurt(m, f, m->hands[i].damage, 0, 0);
}
