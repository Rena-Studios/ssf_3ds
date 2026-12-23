#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "roster.h"
#include "chars.h"
#include "draw.h"
#include "screen.h"

static C2D_SpriteSheet sheet;

void rosterInit(void) {
	sheet = C2D_SpriteSheetLoad("romfs:/gfx/roster.t3x");
	for (size_t n = 0; sheet && n < C2D_SpriteSheetCount(sheet); n++)
		C3D_TexSetFilter(C2D_SpriteSheetGetImage(sheet, n).tex, GPU_NEAREST, GPU_LINEAR);
}

void rosterExit(void) {
	if (sheet) C2D_SpriteSheetFree(sheet);
	sheet = NULL;
}

static const RosterPic *pic(int ch, bool move) {
	for (int i = 0; i < roster_gfx_count; i++) if (!strcmp(roster_gfx[i].id, chars[ch].id)) return &roster_gfx[i].pics[move];
	return NULL;
}

float rosterScale(int ch, bool move, float w, float h, int most) {
	const RosterPic *p = pic(ch, move);
	float s = most;
	while (p && s > .5f && (p->w * s > w || p->h * s > h)) s -= .25f;
	return s;
}

static void draw(int ch, bool move, float x, float y, float scale, bool right, const C2D_ImageTint *tint) {
	const RosterPic *p = pic(ch, move);
	if (!sheet || !p) return;
	C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, p->image), roundf(x - p->w * scale / 2), roundf(y - p->h * scale), 0.5f, tint, right ? scale : -scale, scale);
}

void rosterDraw(int ch, bool move, float x, float y, float scale, bool right, float alpha) {
	C2D_ImageTint tint;
	if (alpha < 1) C2D_PlainImageTint(&tint, C2D_Color32f(1, 1, 1, alpha), 0);
	draw(ch, move, x, y, scale, right, alpha < 1 ? &tint : NULL);
}

void rosterShape(int ch, bool move, float x, float y, float scale, bool right, u32 color) {
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, 1);
	draw(ch, move, x, y, scale, right, &tint);
}

void handDraw(float x, float y, u32 color) {
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, .55f);
	if (sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, 0), roundf(x) - 3, roundf(y), 0.5f, &tint, 1, 1);
}

void label(int font, float x, float y, int align, u32 color, const char *fmt, ...) {
	char s[256];
	va_list a;
	va_start(a, fmt);
	vsnprintf(s, sizeof s, fmt, a);
	va_end(a);
	float line = roundf(fonts[font].ascent * 1.45f);
	TextField f = { .x = align == 1 ? x - 400 : align == 2 ? x - 200 : x, .y = y, .w = 400, .h = 400, .font = font, .align = align, .line = line };
	screenTextColor(&f, s, 0, color);
}

static u32 shade(u32 c, float k) { return COL((c & 255) * k, (c >> 8 & 255) * k, (c >> 16 & 255) * k, 255); }
static u32 light(u32 c) { return COL(((c & 255) + 255) / 2, ((c >> 8 & 255) + 255) / 2, ((c >> 16 & 255) + 255) / 2, 255); }

void panelGrid(void) {
	drawRect(0, 0, BOT_W, BOT_H, GRID_COLOR);
	u32 line = COL(70, 44, 72, 255);
	for (int x = 8; x < BOT_W; x += 16) drawRect(x, 0, 1, BOT_H, line);
	for (int y = 8; y < BOT_H; y += 16) drawRect(0, y, BOT_W, 1, line);
}

static void corner(float x0, float y0, float x1, float y1, float x2, float y2, u32 c) { C2D_DrawTriangle(x0, y0, c, x1, y1, c, x2, y2, c, 0.5f); }

void panelFrame(u32 color, const char *title, const char *keys) {
	u32 edge = light(color);
	// what sticks out of the frame is hidden
	drawRect(0, 0, BOT_W, 24, GRID_COLOR);
	// the sides and the bottom
	drawRect(4, 24, 6, 208, color);
	drawRect(BOT_W - 10, 24, 6, 208, color);
	drawRect(4, 232, BOT_W - 8, 5, color);
	drawRect(10, 30, 1, 202, edge);
	drawRect(BOT_W - 11, 30, 1, 202, edge);
	drawRect(10, 231, BOT_W - 20, 1, edge);
	// the top, with its tab on the right
	drawRect(4, 24, BOT_W - 8, 6, color);
	drawRect(150, 4, 154, 20, color);
	corner(150, 4, 150, 24, 138, 24, color);
	corner(304, 4, 316, 16, 304, 24, color);
	corner(304, 24, 316, 16, 316, 24, color);
	drawRect(150, 4, 154, 1, edge);
	drawRect(10, 30, BOT_W - 20, 1, edge);
	for (int i = 0; i < 3; i++) C2D_DrawLine(146 + i * 5, 23, edge, 156 + i * 5, 5, edge, 1, 0.5f);
	label(FONT_TITLE, 8, 3, 0, COL(255, 255, 255, 255), "%s", title);
	label(FONT_SMALL, 306, 8, 1, COL(255, 255, 255, 255), "%s", keys);
}

void panelBox(float x, float y, float w, float h) {
	drawRect(x + 2, y, w - 4, h, COL(0, 0, 0, 255));
	drawRect(x, y + 2, w, h - 4, COL(0, 0, 0, 255));
	u32 edge = COL(255, 255, 255, 255);
	drawRect(x + 2, y, w - 4, 1, edge);
	drawRect(x + 2, y + h - 1, w - 4, 1, edge);
	drawRect(x, y + 2, 1, h - 4, edge);
	drawRect(x + w - 1, y + 2, 1, h - 4, edge);
}

void panelButton(float x, float y, float w, float h, u32 color, const char *text) {
	drawRect(x, y, w, h, light(color));
	drawRect(x + 1, y + 1, w - 2, h - 2, color);
	drawRect(x + 1, y + h / 2, w - 2, h - h / 2 - 1, shade(color, .75f));
	int font = h >= 28 ? FONT_BIG : FONT_BODY;
	label(font, x + w / 2, y + (h - fonts[font].ascent * 1.3f) / 2, 2, COL(255, 255, 255, 255), "%s", text);
}
