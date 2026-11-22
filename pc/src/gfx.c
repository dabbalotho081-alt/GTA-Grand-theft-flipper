#include "gfx.h"

uint32_t fb[UH][UW];

void ui_clear(void) {
    mem_set(fb, 0, sizeof(fb));
}

// Premultiplied: blending towards an opaque colour moves every channel, alpha included.
uint32_t mix(uint32_t a, uint32_t b, int t) {
    if(t <= 0) return a;
    if(t >= 256) return b;
    int r = C_R(a) + ((C_R(b) - (int)C_R(a)) * t >> 8);
    int g = C_G(a) + ((C_G(b) - (int)C_G(a)) * t >> 8);
    int bl = C_B(a) + ((C_B(b) - (int)C_B(a)) * t >> 8);
    int al = C_A(a) + ((C_A(b) - (int)C_A(a)) * t >> 8);
    return ((uint32_t)al << 24) | ((uint32_t)bl << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

uint32_t shade(uint32_t c, int f) {
    int r = C_R(c) * f >> 8, g = C_G(c) * f >> 8, b = C_B(c) * f >> 8;
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}

static inline void hput(int x, int y, uint32_t c, int alpha) {
    if((unsigned)x >= UW || (unsigned)y >= UH) return;
    fb[y][x] = alpha >= 256 ? c : mix(fb[y][x], c, alpha);
}

void hpx_blend(int hx, int hy, uint32_t c, int alpha) {
    hput(hx, hy, c, alpha);
}

void px(int x, int y, uint32_t c) {
    for(int j = 0; j < UI_S; j++) {
        for(int i = 0; i < UI_S; i++) hput(x * UI_S + i, y * UI_S + j, c, 256);
    }
}

void px_blend(int x, int y, uint32_t c, int alpha) {
    for(int j = 0; j < UI_S; j++) {
        for(int i = 0; i < UI_S; i++) hput(x * UI_S + i, y * UI_S + j, c, alpha);
    }
}

static void hrect(int x, int y, int w, int h, uint32_t c, int alpha) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > UW ? UW : x + w, y1 = y + h > UH ? UH : y + h;
    for(int j = y0; j < y1; j++) {
        for(int i = x0; i < x1; i++) fb[j][i] = alpha >= 256 ? c : mix(fb[j][i], c, alpha);
    }
}

void fill_rect(int x, int y, int w, int h, uint32_t c) {
    hrect(x * UI_S, y * UI_S, w * UI_S, h * UI_S, c, 256);
}

void blend_rect(int x, int y, int w, int h, uint32_t c, int alpha) {
    hrect(x * UI_S, y * UI_S, w * UI_S, h * UI_S, c, alpha);
}

// Frames are one HUD pixel thick: finer than a layout pixel.
void frame_rect(int x, int y, int w, int h, uint32_t c) {
    x *= UI_S;
    y *= UI_S;
    w *= UI_S;
    h *= UI_S;
    hrect(x, y, w, 1, c, 256);
    hrect(x, y + h - 1, w, 1, c, 256);
    hrect(x, y, 1, h, c, 256);
    hrect(x + w - 1, y, 1, h, c, 256);
}

void line(int x0, int y0, int x1, int y1, uint32_t c) {
    x0 *= UI_S;
    y0 *= UI_S;
    x1 *= UI_S;
    y1 *= UI_S;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for(int guard = 0; guard < 4000; guard++) {
        hput(x0, y0, c, 256);
        hput(x0 + 1, y0, c, 256);
        hput(x0, y0 + 1, c, 256);
        if(x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if(e2 >= dy) {
            e += dy;
            x0 += sx;
        }
        if(e2 <= dx) {
            e += dx;
            y0 += sy;
        }
    }
}

// Convex polygon, scanned at HUD resolution with soft left and right edges.
void fill_poly(const V2* p, int n, uint32_t c, int alpha) {
    float ymin = p[0].y, ymax = p[0].y;
    for(int i = 1; i < n; i++) {
        if(p[i].y < ymin) ymin = p[i].y;
        if(p[i].y > ymax) ymax = p[i].y;
    }
    int y0 = (int)(ymin * UI_S + 0.5f), y1 = (int)(ymax * UI_S + 0.5f);
    if(y0 < 0) y0 = 0;
    if(y1 > UH) y1 = UH;
    for(int y = y0; y < y1; y++) {
        float fy = (y + 0.5f) / UI_S, lo = 1e9f, hi = -1e9f;
        for(int i = 0; i < n; i++) {
            V2 a = p[i], b = p[(i + 1) % n];
            if((a.y <= fy && b.y > fy) || (b.y <= fy && a.y > fy)) {
                float x = a.x + (fy - a.y) * (b.x - a.x) / (b.y - a.y);
                if(x < lo) lo = x;
                if(x > hi) hi = x;
            }
        }
        if(lo > hi) continue;
        lo *= UI_S;
        hi *= UI_S;
        if(lo < -1) lo = -1;
        if(hi > UW + 1) hi = UW + 1;
        int xa = (int)lo, xb = (int)hi;
        for(int x = xa; x <= xb; x++) {
            float cov = 1;
            if(x == xa) cov = 1 - (lo - xa);
            if(x == xb) cov = hi - xb;
            if(xa == xb) cov = hi - lo;
            if(cov <= 0) continue;
            hput(x, y, c, (int)(alpha * cov));
        }
    }
}

void fill_circle(float cx, float cy, float r, uint32_t c, int alpha) {
    cx *= UI_S;
    cy *= UI_S;
    r *= UI_S;
    int y0 = (int)(cy - r), y1 = (int)(cy + r) + 1;
    for(int y = y0; y <= y1; y++) {
        if((unsigned)y >= UH) continue;
        float dy = y + 0.5f - cy, w2 = r * r - dy * dy;
        if(w2 < 0) continue;
        float w = m_sqrt(w2);
        float lo = cx - w, hi = cx + w;
        if(lo < -1) lo = -1;
        if(hi > UW + 1) hi = UW + 1;
        int xa = (int)lo, xb = (int)hi;
        for(int x = xa; x <= xb; x++) {
            float cov = 1;
            if(x == xa) cov = 1 - (lo - xa);
            if(x == xb) cov = hi - xb;
            if(cov <= 0) continue;
            hput(x, y, c, (int)(alpha * cov));
        }
    }
}

void fill_rotated(float cx, float cy, float l, float w, float a, uint32_t c, int alpha) {
    float ca = m_cos(a), sa = m_sin(a), hl = l / 2, hw = w / 2;
    V2 p[4] = {
        {cx + ca * hl - sa * hw, cy + sa * hl + ca * hw},
        {cx + ca * hl + sa * hw, cy + sa * hl - ca * hw},
        {cx - ca * hl + sa * hw, cy - sa * hl - ca * hw},
        {cx - ca * hl - sa * hw, cy - sa * hl + ca * hw},
    };
    fill_poly(p, 4, c, alpha);
}

void draw_star(float cx, float cy, float r, uint32_t c) {
    V2 p[10];
    for(int i = 0; i < 10; i++) {
        float a = -PI / 2 + i * PI / 5, rr = i % 2 ? r * 0.45f : r;
        p[i].x = cx + m_cos(a) * rr;
        p[i].y = cy + m_sin(a) * rr;
    }
    // Five triangles from the centre (a star isn't convex).
    for(int i = 0; i < 10; i++) {
        V2 t[3] = {{cx, cy}, p[i], p[(i + 1) % 10]};
        fill_poly(t, 3, c, 256);
    }
}

// --- Text: glyphs are at HUD resolution, positions in layout pixels --------------------------------

static int hud_width(const Font* f, const char* s) {
    int w = 0;
    for(; *s; s++) {
        int ch = (unsigned char)*s;
        if(ch < 32 || ch > 126) ch = '?';
        w += f->glyphs[ch - 32].adv;
    }
    return w;
}

int text_width(const Font* f, const char* s) {
    return (hud_width(f, s) + UI_S - 1) / UI_S;
}

int font_height(const Font* f) {
    return f->height / UI_S;
}

static void glyphs(const Font* f, int hx, int hy, const char* s, uint32_t c, int k) {
    for(; *s; s++) {
        int ch = (unsigned char)*s;
        if(ch < 32 || ch > 126) ch = '?';
        const Glyph* g = &f->glyphs[ch - 32];
        if(ch != ' ') {
            const uint8_t* bits = f->bits + g->off;
            for(int j = 0; j < g->h * k; j++) {
                for(int i = 0; i < g->w * k; i++) {
                    int a = bits[(j / k) * g->w + i / k];
                    if(a) hput(hx + g->x * k + i, hy + g->y * k + j, c, a + (a >> 7));
                }
            }
        }
        hx += g->adv * k;
    }
}

void text(const Font* f, int x, int y, const char* s, uint32_t c) {
    glyphs(f, x * UI_S, y * UI_S, s, c, 1);
}

void text_shadow(const Font* f, int x, int y, const char* s, uint32_t c) {
    glyphs(f, x * UI_S + 2, y * UI_S + 2, s, RGB(0, 0, 0), 1);
    glyphs(f, x * UI_S, y * UI_S, s, c, 1);
}

void text_center(const Font* f, int cx, int y, const char* s, uint32_t c) {
    int hx = cx * UI_S - hud_width(f, s) / 2;
    glyphs(f, hx + 2, y * UI_S + 2, s, RGB(0, 0, 0), 1);
    glyphs(f, hx, y * UI_S, s, c, 1);
}

void text_outline(const Font* f, int x, int y, const char* s, uint32_t c, uint32_t outline) {
    for(int dy = -3; dy <= 3; dy++) {
        for(int dx = -3; dx <= 3; dx++) {
            if(dx * dx + dy * dy <= 10 && (dx || dy)) glyphs(f, x * UI_S + dx, y * UI_S + dy, s, outline, 1);
        }
    }
    glyphs(f, x * UI_S, y * UI_S, s, c, 1);
}

void text_scaled(const Font* f, int x, int y, const char* s, uint32_t c, int k) {
    glyphs(f, x * UI_S, y * UI_S, s, c, k);
}

// Word-wraps text (with '\n' breaks) into a column; returns the y under the last line.
int text_wrap(const Font* f, int x, int y, int w, const char* s, uint32_t c) {
    char line_buf[160];
    int hw = w * UI_S;
    while(*s) {
        int n = 0, last_space = -1, width = 0;
        while(s[n] && s[n] != '\n' && n < 158) {
            int ch = (unsigned char)s[n];
            if(ch < 32 || ch > 126) ch = '?';
            width += f->glyphs[ch - 32].adv;
            if(s[n] == ' ') last_space = n;
            if(width > hw && last_space > 0) {
                n = last_space;
                break;
            }
            n++;
        }
        mem_copy(line_buf, s, (size_t)n);
        line_buf[n] = 0;
        text_shadow(f, x, y, line_buf, c);
        y += font_height(f);
        s += n;
        if(*s == ' ' || *s == '\n') s++;
    }
    return y;
}
