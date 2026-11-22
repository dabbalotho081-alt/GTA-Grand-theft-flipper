// Software drawing into the game's 480x270 framebuffer.
#pragma once

#include "game.h"
#include "font_data.h"

#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define C_R(c) ((c) & 0xFF)
#define C_G(c) (((c) >> 8) & 0xFF)
#define C_B(c) (((c) >> 16) & 0xFF)

extern uint32_t fb[SH][SW];

static inline void px(int x, int y, uint32_t c) {
    if((unsigned)x < SW && (unsigned)y < SH) fb[y][x] = c;
}

uint32_t mix(uint32_t a, uint32_t b, int t); // t 0..256: 0 = a, 256 = b
uint32_t shade(uint32_t c, int f); // f 256 = same, lower darker, higher lighter
void px_blend(int x, int y, uint32_t c, int alpha); // alpha 0..256
void fill_rect(int x, int y, int w, int h, uint32_t c);
void blend_rect(int x, int y, int w, int h, uint32_t c, int alpha);
void frame_rect(int x, int y, int w, int h, uint32_t c);
void line(int x0, int y0, int x1, int y1, uint32_t c);
void fill_poly(const V2* pts, int n, uint32_t c, int alpha); // convex
void fill_circle(float cx, float cy, float r, uint32_t c, int alpha);
// A rectangle of length l and width w centred on (cx, cy), turned to angle a.
void fill_rotated(float cx, float cy, float l, float w, float a, uint32_t c, int alpha);

int text_width(const Font* f, const char* s);
void text(const Font* f, int x, int y, const char* s, uint32_t c); // y is the top
void text_shadow(const Font* f, int x, int y, const char* s, uint32_t c);
void text_center(const Font* f, int cx, int y, const char* s, uint32_t c);
void text_outline(const Font* f, int x, int y, const char* s, uint32_t c, uint32_t outline);
int text_wrap(const Font* f, int x, int y, int w, const char* s, uint32_t c); // returns the y below
void text_scaled(const Font* f, int x, int y, const char* s, uint32_t c, int k);
