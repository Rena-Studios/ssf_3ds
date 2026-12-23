#pragma once
#include "3ds.h"
typedef struct { u16 width, height; } C3D_Tex;
typedef struct { u16 width, height; float left, top, right, bottom; } Tex3DS_SubTexture;
typedef struct { C3D_Tex *tex; const Tex3DS_SubTexture *subtex; } C2D_Image;
typedef struct FakeSheet *C2D_SpriteSheet;
typedef struct { struct { u32 color; float blend; } corners[4]; } C2D_ImageTint;
C2D_SpriteSheet C2D_SpriteSheetLoad(const char *); void C2D_SpriteSheetFree(C2D_SpriteSheet);
size_t C2D_SpriteSheetCount(C2D_SpriteSheet); C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet, size_t);
bool C2D_DrawImageAtRotated(C2D_Image, float, float, float, float, const C2D_ImageTint *, float, float);
bool C2D_DrawImageAt(C2D_Image, float, float, float, const C2D_ImageTint *, float, float);
void C2D_PlainImageTint(C2D_ImageTint *, u32, float);
static inline u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a) { return r | g << 8 | b << 16 | (u32)a << 24; }
static inline u32 C2D_Color32f(float r, float g, float b, float a) { return C2D_Color32(r*255, g*255, b*255, a*255); }
typedef void *C2D_TextBuf; typedef struct { char s[256]; } C2D_Text;
enum { C2D_WithColor = 1, C2D_AlignCenter = 2, C2D_AlignRight = 4 };
C2D_TextBuf C2D_TextBufNew(size_t); void C2D_TextBufDelete(C2D_TextBuf); void C2D_TextBufClear(C2D_TextBuf);
const char *C2D_TextParse(C2D_Text *, C2D_TextBuf, const char *); void C2D_TextOptimize(const C2D_Text *);
void C2D_DrawText(const C2D_Text *, u32, float, float, float, float, float, ...);
bool C2D_DrawRectSolid(float, float, float, float, float, u32);
bool C2D_DrawRectangle(float, float, float, float, float, u32, u32, u32, u32);
bool C2D_DrawCircleSolid(float, float, float, float, u32);
bool C2D_DrawTriangle(float, float, u32, float, float, u32, float, float, u32, float);
bool C2D_DrawLine(float, float, u32, float, float, u32, float, float);
