#include <math.h>
#include <string.h>
#include "screen.h"

static C2D_SpriteSheet creditsheet, howtosheet, bgsheet, menusheet, fightsheet, fontsheet;
static int bg = -1, wantedbg = -1;
static bool wantedmenu, wantedfight, wantedcredits, wantedhowto;

static C2D_SpriteSheet load(const char *path) { return C2D_SpriteSheetLoad(path); }

static void drop(C2D_SpriteSheet *s) {
	if (*s) C2D_SpriteSheetFree(*s);
	*s = NULL;
}

void screenInit(void) { fontsheet = load("romfs:/gfx/fonts.t3x"); }

void screenExit(void) {
	drop(&creditsheet);
	drop(&howtosheet);
	drop(&bgsheet);
	drop(&menusheet);
	drop(&fightsheet);
	drop(&fontsheet);
}

void screenUse(int b, bool m, bool f) {
	wantedbg = b;
	wantedmenu = m;
	wantedfight = f;
}

void screenUseCredits(bool want) { wantedcredits = want; }
void screenUseHowto(bool want) { wantedhowto = want; }

void screenBeginFrame(void) {
	if (!wantedcredits) drop(&creditsheet);
	if (!wantedhowto) drop(&howtosheet);
	if (!wantedmenu) drop(&menusheet);
	if (!wantedfight) drop(&fightsheet);
	if (bg != wantedbg) {
		drop(&bgsheet);
		bg = wantedbg;
		if (bg >= 0) bgsheet = load(backgrounds[bg]);
	}
	if (wantedmenu && !menusheet) {
		menusheet = load("romfs:/gfx/menu.t3x");
		for (size_t n = 0; menusheet && n < C2D_SpriteSheetCount(menusheet); n++)
			C3D_TexSetFilter(C2D_SpriteSheetGetImage(menusheet, n).tex, GPU_LINEAR, GPU_LINEAR);
	}
	if (wantedfight && !fightsheet) fightsheet = load("romfs:/gfx/fight.t3x");
	if (wantedhowto && !howtosheet) howtosheet = load("romfs:/gfx/howto.t3x");
	if (wantedcredits && !creditsheet) creditsheet = load("romfs:/gfx/credits.t3x");
}

void screenBackground(void) {
	if (bgsheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(bgsheet, 0), 0, 0, 0.5f, NULL, 1, 1);
}

static void draw(C2D_SpriteSheet s, const ScreenPic *p, float x, float y, float scale, float alpha) {
	if (!s || p->image < 0 || alpha <= 0) return;
	C2D_ImageTint tint;
	if (alpha < 1) C2D_PlainImageTint(&tint, C2D_Color32f(1, 1, 1, alpha), 0);
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(s, p->image), roundf(x) + p->x * scale, roundf(y) + p->y * scale, 0.5f,
		alpha < 1 ? &tint : NULL, scale, scale);
}

void screenPic(const ScreenPic *p, float x, float y, float alpha) { draw(menusheet, p, x, y, 1, alpha); }

void screenPicIn(const ScreenPic *p, float x, float y, u32 color, float blend) {
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, blend);
	if (menusheet && p->image >= 0) C2D_DrawImageAt(C2D_SpriteSheetGetImage(menusheet, p->image), x + p->x, y + p->y, 0.5f, &tint, 1, 1);
}

void screenFightPic(const ScreenPic *p, float x, float y, float scale, float alpha) { draw(fightsheet, p, x, y, scale, alpha); }

void screenHowto(const ScreenPic *pic) { draw(howtosheet, pic, 0, 0, 1, 1); }

void screenCredits(float t) {
	float y = credits_y + (credits_end - credits_y) * t / CREDITS_FRAMES;
	for (int i = 0; i < CREDITS_PICS; i++) {
		float top = y + credits_pics[i].y;
		if (top < 240 && top > -300) draw(creditsheet, &credits_pics[i], credits_x, y, 1, 1);
	}
}

void screenButton(const MenuButton *b, bool over) { screenPic(over ? &b->over : &b->up, b->x, b->y, 1); }

void screenTurned(const ScreenPic *p, const ButtonMove *m) {
	if (!menusheet || p->image < 0) return;
	C2D_Image img = C2D_SpriteSheetGetImage(menusheet, p->image);
	// turned around where it's placed; citro2d turns around the middle
	float cx = (p->x + img.subtex->width / 2.0f) * m->scale, cy = (p->y + img.subtex->height / 2.0f) * m->scale;
	float c = cosf(m->turn), s = sinf(m->turn);
	C2D_DrawImageAtRotated(img, m->x + cx * c - cy * s, m->y + cx * s + cy * c, 0.5f, m->turn, NULL, m->scale, m->scale);
}

const TextField *screenField(const TextField *f, int count, const char *var) {
	for (int i = 0; i < count; i++) if (!strcmp(f[i].var, var)) return &f[i];
	return NULL;
}

int screenTextColor(const TextField *f, const char *text, int first, u32 color) {
	const Font *font = &fonts[f->font];
	int lines = 0;
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, 1);
	for (const char *p = text; ; p++) {
		const char *end = p + strcspn(p, "\n");
		float w = 0, x = f->x, y = f->y + font->ascent + (lines - first) * f->line;
		for (const char *k = p; k < end; k++) if (*k >= ' ' && *k <= '~') w += font->glyphs[*k - ' '].adv;
		if (f->align == 1) x += f->w - w;
		else if (f->align == 2) x += (f->w - w) / 2;
		bool shown = lines >= first && (lines == first || (lines - first + 1) * f->line <= f->h + 3);
		for (const char *k = p; k < end && shown && fontsheet; k++) {
			if (*k < ' ' || *k > '~') continue;
			const FontGlyph *g = &font->glyphs[*k - ' '];
			if (g->image >= 0)
				C2D_DrawImageAt(C2D_SpriteSheetGetImage(fontsheet, g->image), roundf(x) + g->x, roundf(y) + g->y, 0.5f, &tint, 1, 1);
			x += g->adv;
		}
		lines++;
		if (!*end) return lines;
		p = end;
	}
}

int screenText(const TextField *f, const char *text, int first) { return f ? screenTextColor(f, text, first, f->color) : 0; }
