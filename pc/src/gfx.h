// Drawing the HUD and menus. Layout is in a 480x270 space (SW x SH); the HUD image is twice
// that (UW x UH) so text and shapes stay sharp, and it's premultiplied RGBA so it can sit
// over the 3D scene with soft edges.
#pragma once

#include "game.h"
#include "font_data.h"

#define UI_S 2
#define UW (SW * UI_S)
#define UH (SH * UI_S)

#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define C_R(c) ((c) & 0xFF)
#define C_G(c) (((c) >> 8) & 0xFF)
#define C_B(c) (((c) >> 16) & 0xFF)
#define C_A(c) (((c) >> 24) & 0xFF)

extern uint32_t fb[UH][UW];

void ui_clear(void); // fully transparent
uint32_t mix(uint32_t a, uint32_t b, int t); // t 0..256: 0 = a, 256 = b (all four channels)
uint32_t shade(uint32_t c, int f); // f 256 = same, lower darker, higher lighter
void px(int x, int y, uint32_t c);
void px_blend(int x, int y, uint32_t c, int alpha); // alpha 0..256
void hpx_blend(int hx, int hy, uint32_t c, int alpha); // one HUD pixel (half a layout pixel)
void fill_rect(int x, int y, int w, int h, uint32_t c);
void blend_rect(int x, int y, int w, int h, uint32_t c, int alpha);
void frame_rect(int x, int y, int w, int h, uint32_t c);
void line(int x0, int y0, int x1, int y1, uint32_t c);
void fill_poly(const V2* pts, int n, uint32_t c, int alpha); // convex
void fill_circle(float cx, float cy, float r, uint32_t c, int alpha);
void fill_rotated(float cx, float cy, float l, float w, float a, uint32_t c, int alpha);
void draw_star(float cx, float cy, float r, uint32_t c);

int text_width(const Font* f, const char* s); // layout pixels
int font_height(const Font* f); // layout pixels
void text(const Font* f, int x, int y, const char* s, uint32_t c); // y is the top
void text_shadow(const Font* f, int x, int y, const char* s, uint32_t c);
void text_center(const Font* f, int cx, int y, const char* s, uint32_t c);
void text_outline(const Font* f, int x, int y, const char* s, uint32_t c, uint32_t outline);
int text_wrap(const Font* f, int x, int y, int w, const char* s, uint32_t c); // returns the y below
void text_scaled(const Font* f, int x, int y, const char* s, uint32_t c, int k);
