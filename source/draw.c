#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "fighter_gfx.h"
#include "hud.h"
#include "screen.h"
#include "item.h"

static C2D_TextBuf textbuf;

// P1 red, P2 blue, P3 yellow, P4 green (the chips of VS Mode)
const u32 player_colors[MAX_PLAYERS] = { COL(230, 50, 50, 255), COL(60, 110, 240, 255), COL(225, 190, 30, 255), COL(40, 170, 70, 255) };
const u32 team_colors[3] = { COL(255, 0, 0, 255), COL(0, 255, 0, 255), COL(0, 255, 255, 255) };

// the characters' sprite sheets (romfs:/gfx/<character>.t3x); without one, the
// character is drawn as coloured blocks
static C2D_SpriteSheet sheets[CHAR_COUNT][MAX_CHAR_SHEETS];
static C2D_SpriteSheet uisheet; // portraits, stock icons, logo (romfs:/gfx/ui.t3x)
static C2D_SpriteSheet shotsheets[SHOT_COUNT]; // the projectiles of the characters loaded
#define MAX_STAGE_SHEETS 5
static C2D_SpriteSheet stagesheets[MAX_STAGE_SHEETS]; // the stage's pictures (romfs:/gfx/stage_<id>.t3x)
static const Stage *stage, *wantedstage;
static C2D_SpriteSheet itemsheet; // romfs:/gfx/items.t3x
static C2D_SpriteSheet hudsheet; // the damage meters' glyphs (romfs:/gfx/hud.t3x)
static const CharGfx *gfx[CHAR_COUNT]; // NULL: not loaded
static bool wanted[CHAR_COUNT], tried[CHAR_COUNT];

static void loadLevel(void);

static void freeSheets(int i) {
	for (int k = 0; k < MAX_CHAR_SHEETS; k++) {
		if (sheets[i][k]) C2D_SpriteSheetFree(sheets[i][k]);
		sheets[i][k] = NULL;
	}
	gfx[i] = NULL;
}

void drawInit(void) {
	textbuf = C2D_TextBufNew(4096);
	uisheet = C2D_SpriteSheetLoad(ui_gfx.sheet);
	hudsheet = C2D_SpriteSheetLoad(hud_sheet_path);
	itemsheet = C2D_SpriteSheetLoad("romfs:/gfx/items.t3x");
	for (size_t n = 0; itemsheet && n < C2D_SpriteSheetCount(itemsheet); n++)
		C3D_TexSetFilter(C2D_SpriteSheetGetImage(itemsheet, n).tex, GPU_NEAREST, GPU_LINEAR);
}

void drawUseStage(const Stage *s) { wantedstage = s; }

static void loadStage(void) {
	for (int k = 0; k < MAX_STAGE_SHEETS; k++) {
		if (stagesheets[k]) C2D_SpriteSheetFree(stagesheets[k]);
		stagesheets[k] = NULL;
	}
	stage = wantedstage;
	for (int k = 0; stage && k < stage->sheet_count && k < MAX_STAGE_SHEETS; k++) {
		stagesheets[k] = C2D_SpriteSheetLoad(stage->sheets[k]);
		for (size_t n = 0; stagesheets[k] && n < C2D_SpriteSheetCount(stagesheets[k]); n++)
			C3D_TexSetFilter(C2D_SpriteSheetGetImage(stagesheets[k], n).tex, GPU_NEAREST, GPU_NEAREST);
	}
}

static void loadSheets(int i) {
	const CharGfx *g = charGfx(chars[i].id);
	if (!g || g->sheet_count > MAX_CHAR_SHEETS) return;
	for (int k = 0; k < g->sheet_count; k++) {
		sheets[i][k] = C2D_SpriteSheetLoad(g->sheets[k]);
		// all or nothing: without every atlas, the blocks
		if (!sheets[i][k]) { freeSheets(i); return; }
		// pixel art: sharp when zoomed in, smooth when zoomed out
		for (size_t n = 0; n < C2D_SpriteSheetCount(sheets[i][k]); n++)
			C3D_TexSetFilter(C2D_SpriteSheetGetImage(sheets[i][k], n).tex, GPU_NEAREST, GPU_LINEAR);
	}
	gfx[i] = g;
}

void drawUseCharacters(const int *list, int n) {
	memset(wanted, 0, sizeof wanted);
	for (int k = 0; k < n; k++) {
		if (list[k] < 0) continue;
		wanted[list[k]] = true;
		if (chars[list[k]].becomes >= 0) wanted[chars[list[k]].becomes] = true;
	}
}

bool drawHasCharacter(int ch) { return gfx[ch] != NULL; }

void drawExit(void) {
	C2D_TextBufDelete(textbuf);
	if (uisheet) C2D_SpriteSheetFree(uisheet);
	for (int i = 0; i < SHOT_COUNT; i++) if (shotsheets[i]) C2D_SpriteSheetFree(shotsheets[i]);
	wantedstage = NULL;
	loadStage();
	drawUseLevel(false, false, 0);
	loadLevel();
	if (hudsheet) C2D_SpriteSheetFree(hudsheet);
	if (itemsheet) C2D_SpriteSheetFree(itemsheet);
	for (int i = 0; i < CHAR_COUNT; i++) freeSheets(i);
}
void drawBeginFrame(void) {
	C2D_TextBufClear(textbuf);
	// the last frame is drawn: its textures can go. All the old ones first, for the memory.
	for (int i = 0; i < CHAR_COUNT; i++)
		if (!wanted[i]) { if (gfx[i]) freeSheets(i); tried[i] = false; }
	if (stage != wantedstage) loadStage();
	loadLevel();
	for (int i = 0; i < CHAR_COUNT; i++)
		if (wanted[i] && !tried[i]) { tried[i] = true; loadSheets(i); }
	bool shots[SHOT_COUNT] = {false};
	for (int i = 0; i < CHAR_COUNT; i++)
		for (int k = 0; gfx[i] && k < gfx[i]->spawn_count; k++) shots[gfx[i]->spawns[k].shot] = true;
	for (int i = 0; i < SHOT_COUNT; i++) {
		if (!shots[i] && shotsheets[i]) { C2D_SpriteSheetFree(shotsheets[i]); shotsheets[i] = NULL; }
		if (!shots[i] || shotsheets[i]) continue;
		shotsheets[i] = C2D_SpriteSheetLoad(shot_gfx[i].sheet);
		for (size_t n = 0; shotsheets[i] && n < C2D_SpriteSheetCount(shotsheets[i]); n++)
			C3D_TexSetFilter(C2D_SpriteSheetGetImage(shotsheets[i], n).tex, GPU_NEAREST, GPU_LINEAR);
	}
}

static void textv(float x, float y, float size, u32 color, u32 flags, bool outline, const char *fmt, va_list a) {
	char s[256];
	vsnprintf(s, sizeof s, fmt, a);
	C2D_Text t;
	C2D_TextParse(&t, textbuf, s);
	C2D_TextOptimize(&t);
	if (outline) {
		u32 dark = COL(0, 0, 0, (color >> 24) & 0xFF);
		for (int dx = -1; dx <= 1; dx++)
			for (int dy = -1; dy <= 1; dy++)
				if (dx || dy) C2D_DrawText(&t, C2D_WithColor | flags, x + dx, y + dy, 0.5f, size, size, dark);
	}
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0.5f, size, size, color);
}

void drawText(float x, float y, float size, u32 color, u32 flags, const char *fmt, ...) {
	va_list a;
	va_start(a, fmt);
	textv(x, y, size, color, flags, false, fmt, a);
	va_end(a);
}

void drawTextOutlined(float x, float y, float size, u32 color, u32 flags, const char *fmt, ...) {
	va_list a;
	va_start(a, fmt);
	textv(x, y, size, color, flags, true, fmt, a);
	va_end(a);
}

void drawRect(float x, float y, float w, float h, u32 color) { C2D_DrawRectSolid(x, y, 0.5f, w, h, color); }

void drawFrame(float x, float y, float w, float h, float t, u32 color) {
	drawRect(x, y, w, t, color);
	drawRect(x, y + h - t, w, t, color);
	drawRect(x, y, t, h, color);
	drawRect(x + w - t, y, t, h, color);
}

static u32 withAlpha(u32 c, int alpha) {
	u32 a = ((c >> 24) & 0xFF) * alpha / 100;
	return (c & 0xFFFFFF) | a << 24;
}

// --- camera ---

#define PAGE_SCALE (TOP_H / 400.0f)
#define PAGE_X0 ((TOP_W - 700 * PAGE_SCALE) / 2)

// a position in the battle clip on the top screen
static void clipToScreen(const Camera *c, const Stage *s, float x, float y, float *sx, float *sy) {
	*sx = PAGE_X0 + (s->pagex + c->panx + x * s->pagescale) * PAGE_SCALE;
	*sy = (s->pagey + c->pany + y * s->pagescaley) * PAGE_SCALE;
}

// how far the stage is moved: around player 1 as in the original, or the same way
// around who's playing on this console
static void viewOf(const Camera *c, const Match *m, float *dx, float *dy) {
	float x, y;
	matchView(m, dx, dy);
	if (!c->who) return;
	const Fighter *f = &m->f[c->who];
	matchClip(m, c->who, &x, &y); // (with player 1's view)
	// between the clip's two origins, so that turning around doesn't move the stage
	*dx = 350 - f->x;
	*dy -= y - m->f[0].clipy;
}

static void cameraPlace(Camera *c, const Match *m) {
	float dx, dy;
	viewOf(c, m, &dx, &dy);
	c->scale = m->stage->pagescale * PAGE_SCALE;
	c->scaley = m->stage->pagescaley * PAGE_SCALE;
	clipToScreen(c, m->stage, dx, dy, &c->x0, &c->y0);
}

// matchClip(), in this camera's view
static void clipOf(const Camera *c, const Match *m, int i, float *x, float *y) {
	float ax, ay, bx, by;
	matchClip(m, i, x, y);
	matchView(m, &ax, &ay);
	viewOf(c, m, &bx, &by);
	*x += bx - ax;
	*y += by - ay;
}

// The names' follow(): a = 50 facing left. Past the limits a name waits
// there: it only follows again from inside them (player 1's y test starts at
// 25, so its name would stay up there; its clip never goes that high).
static void followTags(Camera *c, const Match *m) {
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &m->f[i];
		if (f->dead) continue;
		float x, y, *tx = &c->tagx[i], *ty = &c->tagy[i];
		clipOf(c, m, i, &x, &y);
		if (*tx > 5 && *tx < 645) *tx = x - (f->facingright ? 0 : 50);
		if (*ty > (i != c->who ? 5 : 25) && *ty < 380) *ty = y - 40;
		*tx = floorf(*tx + .5f); // Math.round()
		*ty = floorf(*ty + .5f);
		if (*tx <= 5) *tx = 6;
		else if (*tx >= 645) *tx = 644;
		if (*ty <= 5) *ty = 6;
		else if (*ty >= 380) *ty = 379;
	}
}

void cameraInit(Camera *c, const Match *m, int who) {
	memset(c, 0, sizeof *c);
	c->who = who;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		clipOf(c, m, i, &c->tagx[i], &c->tagy[i]);
		c->tagy[i] -= 25;
	}
	followTags(c, m);
	cameraPlace(c, m);
}

// panLeft(), panRight(), panUp(), panDown(): faster every frame, up to 4 px
static void pan(float *at, int *speed, int dir) {
	if (*speed < 8) ++*speed;
	*at += dir * *speed / 2.0f;
}

// slowLeft(), slowRight(), slowUp(), slowDown(): back to the middle, slower and slower
static void slow(float *at, int *speed) {
	int dir = *at < 0 ? 1 : -1;
	*at += dir * *speed / 2.0f;
	if (*speed > 1) --*speed;
	if (*at * dir >= 0) *at = 0;
}

// the battle clip's onClipEvent(enterFrame)
void cameraUpdate(Camera *c, const Match *m) {
	const Fighter *f = &m->f[c->who];
	if (!f->dead) {
		float max = f->st->maxmove;
		if (f->movingright && c->panx < 36) pan(&c->panx, &c->panspeedx, 1);
		else if (f->movingleft && c->panx > -36) pan(&c->panx, &c->panspeedx, -1);
		else if (c->panx != 0 && !f->movingleft && !f->movingright
				&& (c->panx < 0 ? f->speed > -max + 2 : f->speed < max - 2))
			slow(&c->panx, &c->panspeedx);
		if (!f->onground && f->falling && c->pany < 36) pan(&c->pany, &c->panspeedy, 1);
		else if (!f->onground && !f->falling && c->pany > -36) pan(&c->pany, &c->panspeedy, -1);
		else if (c->pany != 0 && f->onground) slow(&c->pany, &c->panspeedy);
	}
	followTags(c, m);
	cameraPlace(c, m);
}

static void toScreen(const Camera *c, float x, float y, float *sx, float *sy) {
	*sx = c->x0 + x * c->scale;
	*sy = c->y0 + y * c->scaley;
}

// --- players ---

// Without the sprite sheet: a block in the character's colours, an eye toward
// where it faces, and an arm for the attacks.
static void drawBlocks(Pose pose, bool right, float sx, float sy, float s, u32 tint, int alpha) {
	float w = BLOCK_W * s, h = BLOCK_H * s;
	float dir = right ? 1 : -1;
	u32 c1 = withAlpha(tint ? tint : COL(120, 120, 140, 255), alpha);
	u32 c2 = withAlpha(tint ? tint : COL(80, 80, 110, 255), alpha);
	u32 white = withAlpha(COL(255, 255, 255, 255), alpha);
	u32 black = withAlpha(COL(20, 20, 20, 255), alpha);

	if (pose == POSE_ROLL) {
		C2D_DrawCircleSolid(sx, sy - h * .35f, 0.5f, h * .38f, c1);
		C2D_DrawCircleSolid(sx, sy - h * .35f, 0.5f, h * .22f, c2);
		return;
	}
	if (pose == POSE_DUCK) h *= .6f;
	float lean = 0;
	if (pose == POSE_RUN) lean = 3 * s * dir;
	if (pose == POSE_HURT) lean = -4 * s * dir;
	float x = sx - w / 2, y = sy - h;
	// legs/body/head in two colours
	drawRect(x, y + h * .62f, w, h * .38f, c2);
	drawRect(x + lean, y, w, h * .64f, c1);
	// eye
	float ex = sx + lean + dir * w * .22f - 2.5f * s, ey = y + h * .22f;
	drawRect(ex, ey, 5 * s, 6 * s, white);
	drawRect(ex + (right ? 2.5f : 0) * s, ey + 1.5f * s, 2.5f * s, 3.5f * s, black);
	// arm or leg out for the attacks
	switch (pose) {
	case POSE_ATTACK_NORMAL: drawRect(right ? sx + w * .3f : sx - w * .3f - 14 * s, y + h * .35f, 14 * s, 6 * s, c1); break;
	case POSE_ATTACK_FORWARD: drawRect(right ? sx + w * .3f : sx - w * .3f - 22 * s, y + h * .3f, 22 * s, 8 * s, c1); break;
	case POSE_ATTACK_UP: drawRect(sx - 3 * s, y - 16 * s, 6 * s, 18 * s, c1); break;
	case POSE_ATTACK_DOWN: drawRect(sx - 3 * s, sy - 2 * s, 6 * s, 14 * s, c2); break;
	case POSE_JUMP: drawRect(sx - dir * w * .5f - 3 * s, y + h * .1f, 6 * s, 12 * s, c1); break;
	default: break;
	}
}

static void drawScaled(int ch, Pose pose, int posetime, bool onground, bool right, float sx, float sy,
		float s, float vs, bool flash, int alpha) {
	if (!gfx[ch]) {
		drawBlocks(pose, right, sx, sy, s, flash ? COL(255, 255, 255, 255) : 0, alpha);
		return;
	}
	int i = animImage(gfx[ch], pose, posetime, onground);
	if (i < 0) return;
	const SpriteImage *si = &gfx[ch]->images[i];
	C2D_ImageTint tint;
	bool tinted = flash || alpha < 100;
	if (tinted) C2D_PlainImageTint(&tint, C2D_Color32f(1, 1, 1, alpha / 100.0f), flash ? .6f : 0);
	C2D_Image img = C2D_SpriteSheetGetImage(sheets[ch][si->sheet], si->index);
	// facing left: the same image mirrored around the feet. citro2d draws a
	// flipped image (negative width) rightwards from x, so x is its left edge.
	float x = right ? sx + si->x * s : sx - (si->x + img.subtex->width) * s;
	C2D_DrawImageAt(img, x, sy + si->y * vs, 0.5f, tinted ? &tint : NULL, right ? s : -s, vs);
}

void drawCharacter(int ch, Pose pose, int posetime, bool onground, bool right, float sx, float sy,
		float s, bool flash, int alpha) {
	drawScaled(ch, pose, posetime, onground, right, sx, sy, s, s, flash, alpha);
}

bool drawUi(int image, float x, float y, float scale, float grey, int alpha) {
	if (!uisheet || image < 0) return false;
	C2D_ImageTint tint;
	bool tinted = grey > 0 || alpha < 100;
	// greyed out: blended toward dark grey
	if (tinted) C2D_PlainImageTint(&tint, C2D_Color32f(.25f, .25f, .28f, alpha / 100.0f), grey);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(uisheet, image), x, y, 0.5f, tinted ? &tint : NULL, scale, scale);
	return true;
}

float charCenter(int ch, Pose pose, int posetime) {
	return gfx[ch] ? animCenter(gfx[ch], pose, posetime, true) : 0;
}

static void drawFighter(const Fighter *f, const Camera *c, unsigned frame) {
	if (f->dead) return;
	float sx, sy;
	toScreen(c, f->x, f->y, &sx, &sy);
	bool flash = f->hurt && (frame / 2) % 2;
	drawScaled(f->ch, f->pose, f->posetime, f->onground, f->facingright, sx, sy, c->scale * f->scale, c->scaley * f->scale, flash, f->alpha);
}

static C2D_SpriteSheet stageSheet(const Stage *s, int sheet) { return s == stage ? stagesheets[sheet] : NULL; }

// "Player 1" to "Player 4" (player1_mc...: under the players or over them, by
// the stage), on whole pixels; hidden once the player is out
static void drawTags(const Match *m, const Camera *c) {
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const StageTag *t = &m->stage->tags[i];
		C2D_SpriteSheet sheet = stageSheet(m->stage, t->sheet);
		if (m->f[i].dead || !sheet) continue;
		float x, y;
		clipToScreen(c, m->stage, c->tagx[i], c->tagy[i], &x, &y);
		C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, t->image), roundf(x) + t->x, roundf(y) + t->y, 0.5f, NULL, 1, 1);
	}
}

// --- stage ---

// The backdrop, which stays where it is on the page, then the pictures, scaled
// as their clips are (their bitmap fills aren't smoothed).
static void drawStage(const Stage *st, const Camera *c) {
	for (int i = 0; i < st->back_count; i++) {
		const StagePic *p = &st->back[i];
		C2D_SpriteSheet sheet = stageSheet(st, p->sheet);
		if (sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, p->image), PAGE_X0 + p->x * PAGE_SCALE, p->y * PAGE_SCALE,
			0.5f, NULL, p->scalex * PAGE_SCALE, p->scaley * PAGE_SCALE);
	}
	bool drawn = false;
	for (int i = 0; i < st->pic_count; i++) {
		const StagePic *p = &st->pics[i];
		C2D_SpriteSheet sheet = stageSheet(st, p->sheet);
		if (!sheet) continue;
		drawn = true;
		C2D_Image img = C2D_SpriteSheetGetImage(sheet, p->image);
		float x, y, sx = p->scalex * c->scale, sy = p->scaley * c->scaley;
		toScreen(c, p->x, p->y, &x, &y);
		if (x > TOP_W || y > TOP_H || x + img.subtex->width * sx < 0 || y + img.subtex->height * sy < 0) continue;
		C2D_DrawImageAt(img, x, y, 0.5f, NULL, sx, sy);
	}
	if (drawn) return;
	// without the sheets: the boxes stood on
	for (int i = 0; i < st->ground_count + st->platform_count; i++) {
		const Box *b = i < st->ground_count ? &st->grounds[i] : &st->platforms[i - st->ground_count];
		float x, y;
		toScreen(c, b->x, b->y, &x, &y);
		drawRect(x, y, b->w * c->scale, b->h * c->scaley, i < st->ground_count ? COL(40, 44, 70, 255) : COL(120, 200, 255, 255));
	}
}

// --- damage meters ---

// a text field of the meters, or its shadow, its glyphs drawn at 1:1 (they are drawn at their size)
static void drawField(const HudField *fd, const char *text, bool shadow) {
	const HudFont *font = &hud_fonts[fd->font];
	const HudGlyph *gl[16];
	int n = 0;
	float w = 0;
	for (const char *p = text; *p && n < 16; p++) {
		const char *k = strchr(hud_chars, *p);
		if (!k || !*p) continue;
		gl[n] = &font->glyphs[k - hud_chars];
		w += gl[n++]->adv;
	}
	float x = fd->x, y = fd->y + font->ascent;
	if (fd->align == 1) x += fd->w - w;
	else if (fd->align == 2) x += (fd->w - w) / 2;
	C2D_ImageTint tint;
	bool tinted = !shadow && fd->color != 0xffffffff;
	if (tinted) C2D_PlainImageTint(&tint, fd->color, 1);
	for (int i = 0; i < n; i++) {
		if (gl[i]->image >= 0)
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(hudsheet, gl[i]->image + shadow),
				roundf(x + gl[i]->x) + (shadow ? gl[i]->shadowx : 0),
				roundf(y + gl[i]->y) + (shadow ? gl[i]->shadowy : 0), 0.5f, tinted ? &tint : NULL, 1, 1);
		x += gl[i]->adv;
	}
}

// player1health to player4health: hidden once the player is out; no lives in a
// match without them. The drop shadow is the whole meter's: all of it goes under.
static void drawMeters(const Match *m, int set) {
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &m->f[i];
		const HudPlayer *h = &hud_players[set][i];
		if (f->dead) continue;
		const CharGfx *g = f->icon;
		float hx = 0, hy = 0;
		if (g) { hx = h->headx + g->lifex * h->scale; hy = h->heady + g->lifey * h->scale; }
		char lives[16], health[16];
		snprintf(lives, sizeof lives, m->uselives ? "x %d" : "", f->lives);
		snprintf(health, sizeof health, "%d%%", f->health);
		if (hudsheet) {
			const HudShadow *sh = g && g->life >= 0 ? &hud_lifeshadows[g->life] : NULL;
			if (sh && sh->image >= 0)
				C2D_DrawImageAt(C2D_SpriteSheetGetImage(hudsheet, sh->image), hx + sh->x, hy + sh->y, 0.5f, NULL, 1, 1);
			drawField(&h->lives, lives, true);
			drawField(&h->health, health, true);
		}
		if (g) drawUi(g->life, hx, hy, h->scale, 0, 100);
		if (f->score) {
			const ScoreFrame *s = &score_frames[f->score - 1];
			screenFightPic(&score_pics[f->score > SCORE_FRAMES], h->headx + s->x * h->scale, h->heady + s->y * h->scale, 1, s->alpha);
		}
		if (!hudsheet) continue;
		drawField(&h->lives, lives, false);
		drawField(&h->health, health, false);
	}
}

// the hands' health and their icons, where players 4 and 3 have theirs
static void drawHands(const Match *m, int set) {
	for (int i = 0; i < 2; i++) {
		const Hand *h = &m->hands[i];
		if (!h->exist || h->dead) continue;
		char s[16];
		snprintf(s, sizeof s, "%d%%", h->health);
		const PlacedPic *p = &solo_pics[i ? SPIC_CRAZYHAND : SPIC_MASTERHAND];
		screenFightPic(&p->pic, p->x, p->y, 1, 1);
		if (!hudsheet) continue;
		drawField(&hud_players[set][3 - i].health, s, true);
		drawField(&hud_players[set][3 - i].health, s, false);
	}
}

// Clock_mc: two digits each, the ":" in the clip
static void drawClock(const Match *m, int set) {
	if (!m->timer || !hudsheet) return;
	const HudClock *h = &hud_clocks[set];
	char t[3][16];
	snprintf(t[0], sizeof t[0], "%02d", m->minutes);
	snprintf(t[1], sizeof t[1], "%02d", m->seconds);
	snprintf(t[2], sizeof t[2], "%02d", m->hundredths);
	for (int shadow = 1; shadow >= 0; shadow--) {
		drawField(&h->minutes, t[0], shadow);
		drawField(&h->colon, ":", shadow);
		drawField(&h->seconds, t[1], shadow);
		drawField(&h->hundredths, t[2], shadow);
	}
}

// a projectile (its clip at depth 10 of the stage: over the players)
static void drawShot(const Shot *s, const Camera *c) {
	if (!s->on || !shotsheets[s->kind]) return;
	const ShotFrame *fr = &shot_gfx[s->kind].frames[s->t];
	if (fr->image < 0) return;
	C2D_Image img = C2D_SpriteSheetGetImage(shotsheets[s->kind], fr->image);
	// mirrored: around its origin; citro2d draws a flipped image rightwards from x
	float x = s->mirrored ? s->x - fr->x - img.subtex->width : s->x + fr->x, sx, sy;
	toScreen(c, x, s->y + fr->y, &sx, &sy);
	C2D_DrawImageAt(img, sx, sy, 0.5f, NULL, s->mirrored ? -c->scale : c->scale, c->scaley);
}

// the items, in front of the players, the newest slots over the others
static void drawItems(const Match *m, const Camera *c) {
	for (int i = 0; i < MAX_ITEMS && itemsheet; i++)
		for (int k = 0; k < 2 && m->items[i].on; k++) {
			const Item *it = &m->items[i];
			int image;
			float x, y, sx, sy;
			if (!itemPicture(it, k, &image, &x, &y)) continue;
			C2D_Image img = C2D_SpriteSheetGetImage(itemsheet, image);
			toScreen(c, it->mirrored ? it->x - x - img.subtex->width : it->x + x, it->y + y, &sx, &sy);
			C2D_DrawImageAt(img, sx, sy, 0.5f, NULL, it->mirrored ? -c->scale : c->scale, c->scaley);
		}
}

// --- the single player modes ---

static C2D_SpriteSheet enemysheet, targetsheet, handsheets[2][2];
static bool wantenemies, wanttargets;
static int wanthands;

void drawUseLevel(bool enemies, bool targets, int hands) {
	wantenemies = enemies;
	wanttargets = targets;
	wanthands = hands;
}

static void useSheet(C2D_SpriteSheet *s, bool want, const char *path, bool nearest) {
	if (!want && *s) { C2D_SpriteSheetFree(*s); *s = NULL; }
	if (!want || *s) return;
	*s = C2D_SpriteSheetLoad(path);
	for (size_t n = 0; *s && nearest && n < C2D_SpriteSheetCount(*s); n++)
		C3D_TexSetFilter(C2D_SpriteSheetGetImage(*s, n).tex, GPU_NEAREST, GPU_NEAREST);
}

static void loadLevel(void) {
	useSheet(&enemysheet, wantenemies, "romfs:/gfx/level_enemies.t3x", false);
	useSheet(&targetsheet, wanttargets, "romfs:/gfx/level_targetart.t3x", false);
	for (int h = 0; h < 2; h++)
		for (int k = 0; k < 2; k++) useSheet(&handsheets[h][k], h < wanthands, hand_gfx[h].sheets[k], true);
}

static void drawEnemies(const Match *m, const Camera *c) {
	for (int i = 0; i < MAX_ENEMIES && enemysheet; i++) {
		const Enemy *e = &m->enemies[i];
		if (!e->on) continue;
		const EnemyKind *k = &enemy_kinds[e->kind];
		const EnemyFrame *f = e->dead ? &k->dead[e->t < k->dead_count ? e->t : k->dead_count - 1] : &k->stance[e->t % k->stance_count];
		if (f->image < 0) continue;
		C2D_Image img = C2D_SpriteSheetGetImage(enemysheet, f->image);
		float x, y;
		toScreen(c, e->x + (e->dead ? 0 : k->originx), e->y + (e->dead ? 0 : k->originy), &x, &y);
		bool flip = e->flipped && !e->dead;
		x = roundf(x) + (flip ? -f->x - img.subtex->width : f->x);
		if (x > TOP_W || x + img.subtex->width < 0) continue;
		C2D_DrawImageAt(img, x, roundf(y) + f->y, 0.5f, NULL, flip ? -1 : 1, 1);
	}
}

static void drawTargets(const Match *m, const Camera *c) {
	for (int i = 0; i < TARGETS && targetsheet && m->targetset; i++) {
		const Target *t = &m->targets[i];
		if (t->broken >= TARGET_FRAMES) continue;
		const TargetPoint *p = &m->targetset->targets[i].points[t->t];
		const ScreenPic *f = &target_pics[t->broken];
		float x, y;
		toScreen(c, p->x, p->y, &x, &y);
		if (f->image >= 0) C2D_DrawImageAt(C2D_SpriteSheetGetImage(targetsheet, f->image), roundf(x) + f->x, roundf(y) + f->y, 0.5f, NULL, 1, 1);
	}
}

static void drawBosses(const Match *m, const Camera *c) {
	for (int i = 0; i < 2; i++) {
		const Hand *h = &m->hands[i];
		if (!h->exist) continue;
		const HandFrame *f = &hand_gfx[i].frames[h->frame];
		float x, y, sx = hand_gfx[i].scale * c->scale, sy = hand_gfx[i].scale * c->scaley;
		toScreen(c, h->x, h->y, &x, &y);
		// (the last frames of the dying hand are empty)
		const ScreenPic *p = hand_gfx[i].images[f->first + (f->count > 1 ? h->dead && h->inner >= f->count ? f->count - 1 : h->inner % f->count : 0)];
		for (int k = 0; k < 2; k++) {
			if (p[k].image < 0 || !handsheets[i][p[k].image / 1000]) continue;
			C2D_DrawImageAt(C2D_SpriteSheetGetImage(handsheets[i][p[k].image / 1000], p[k].image % 1000), x + p[k].x * sx, y + p[k].y * sy, 0.5f, NULL, sx, sy);
		}
	}
}

void drawMatch(const Match *m, const Camera *c, unsigned frame) {
	drawStage(m->stage, c);
	if (m->names && !m->stage->tagsover) drawTags(m, c);
	drawBosses(m, c);
	drawTargets(m, c);
	drawEnemies(m, c);
	// player 1 in front
	for (int i = 1; i <= MAX_PLAYERS; i++) drawFighter(&m->f[i % MAX_PLAYERS], c, frame);
	if (m->names && m->stage->tagsover) drawTags(m, c);
	for (int i = 0; i < MAX_PLAYERS; i++) drawShot(&m->f[i].shot, c);
	drawItems(m, c);
}

void drawMatchHud(const Match *m, int set) {
	drawMeters(m, set);
	drawClock(m, set);
	drawHands(m, set);
}
