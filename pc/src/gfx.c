#include "gfx.h"

uint32_t fb[SH][SW];

const uint32_t* game_pixels(void) {
    return &fb[0][0];
}

uint32_t mix(uint32_t a, uint32_t b, int t) {
    if(t <= 0) return a;
    if(t >= 256) return b;
    int r = C_R(a) + ((C_R(b) - (int)C_R(a)) * t >> 8);
    int g = C_G(a) + ((C_G(b) - (int)C_G(a)) * t >> 8);
    int bl = C_B(a) + ((C_B(b) - (int)C_B(a)) * t >> 8);
    return RGB(r, g, bl);
}

uint32_t shade(uint32_t c, int f) {
    int r = C_R(c) * f >> 8, g = C_G(c) * f >> 8, b = C_B(c) * f >> 8;
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}

void px_blend(int x, int y, uint32_t c, int alpha) {
    if((unsigned)x < SW && (unsigned)y < SH) fb[y][x] = mix(fb[y][x], c, alpha);
}

void fill_rect(int x, int y, int w, int h, uint32_t c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SW ? SW : x + w, y1 = y + h > SH ? SH : y + h;
    for(int j = y0; j < y1; j++) {
        for(int i = x0; i < x1; i++) fb[j][i] = c;
    }
}

void blend_rect(int x, int y, int w, int h, uint32_t c, int alpha) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SW ? SW : x + w, y1 = y + h > SH ? SH : y + h;
    for(int j = y0; j < y1; j++) {
        for(int i = x0; i < x1; i++) fb[j][i] = mix(fb[j][i], c, alpha);
    }
}

void frame_rect(int x, int y, int w, int h, uint32_t c) {
    fill_rect(x, y, w, 1, c);
    fill_rect(x, y + h - 1, w, 1, c);
    fill_rect(x, y, 1, h, c);
    fill_rect(x + w - 1, y, 1, h, c);
}

void line(int x0, int y0, int x1, int y1, uint32_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for(int guard = 0; guard < 2000; guard++) {
        px(x0, y0, c);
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

// Convex polygon: for each row, the span between the leftmost and rightmost edge crossings,
// sampled at pixel centres.
void fill_poly(const V2* p, int n, uint32_t c, int alpha) {
    float ymin = p[0].y, ymax = p[0].y;
    for(int i = 1; i < n; i++) {
        if(p[i].y < ymin) ymin = p[i].y;
        if(p[i].y > ymax) ymax = p[i].y;
    }
    int y0 = (int)(ymin + 0.5f), y1 = (int)(ymax + 0.5f);
    if(y0 < 0) y0 = 0;
    if(y1 > SH) y1 = SH;
    for(int y = y0; y < y1; y++) {
        float fy = y + 0.5f, lo = 1e9f, hi = -1e9f;
        for(int i = 0; i < n; i++) {
            V2 a = p[i], b = p[(i + 1) % n];
            if((a.y <= fy && b.y > fy) || (b.y <= fy && a.y > fy)) {
                float x = a.x + (fy - a.y) * (b.x - a.x) / (b.y - a.y);
                if(x < lo) lo = x;
                if(x > hi) hi = x;
            }
        }
        if(lo > hi) continue;
        int xa = (int)(lo + 0.5f), xb = (int)(hi + 0.5f);
        if(xa < 0) xa = 0;
        if(xb > SW) xb = SW;
        if(alpha >= 256) {
            for(int x = xa; x < xb; x++) fb[y][x] = c;
        } else {
            for(int x = xa; x < xb; x++) fb[y][x] = mix(fb[y][x], c, alpha);
        }
    }
}

void fill_circle(float cx, float cy, float r, uint32_t c, int alpha) {
    int y0 = (int)(cy - r), y1 = (int)(cy + r) + 1;
    for(int y = y0; y <= y1; y++) {
        if((unsigned)y >= SH) continue;
        float dy = y + 0.5f - cy, w2 = r * r - dy * dy;
        if(w2 < 0) continue;
        float w = m_sqrt(w2);
        int xa = (int)(cx - w + 0.5f), xb = (int)(cx + w + 0.5f);
        if(xa < 0) xa = 0;
        if(xb > SW) xb = SW;
        for(int x = xa; x < xb; x++) fb[y][x] = alpha >= 256 ? c : mix(fb[y][x], c, alpha);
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

// --- Text ------------------------------------------------------------------------------------------------

int text_width(const Font* f, const char* s) {
    int w = 0;
    for(; *s; s++) {
        int ch = (unsigned char)*s;
        if(ch < 32 || ch > 126) ch = '?';
        w += f->glyphs[ch - 32].adv;
    }
    return w;
}

void text(const Font* f, int x, int y, const char* s, uint32_t c) {
    for(; *s; s++) {
        int ch = (unsigned char)*s;
        if(ch < 32 || ch > 126) ch = '?';
        const Glyph* g = &f->glyphs[ch - 32];
        if(ch != ' ') {
            const uint8_t* bits = f->bits + g->off;
            for(int j = 0; j < g->h; j++) {
                for(int i = 0; i < g->w; i++) {
                    int a = bits[j * g->w + i];
                    if(a) px_blend(x + g->x + i, y + g->y + j, c, a + (a >> 7));
                }
            }
        }
        x += g->adv;
    }
}

void text_shadow(const Font* f, int x, int y, const char* s, uint32_t c) {
    text(f, x + 1, y + 1, s, RGB(0, 0, 0));
    text(f, x, y, s, c);
}

void text_center(const Font* f, int cx, int y, const char* s, uint32_t c) {
    text_shadow(f, cx - text_width(f, s) / 2, y, s, c);
}

void text_outline(const Font* f, int x, int y, const char* s, uint32_t c, uint32_t outline) {
    for(int dy = -2; dy <= 2; dy++) {
        for(int dx = -2; dx <= 2; dx++) {
            if(dx * dx + dy * dy <= 5 && (dx || dy)) text(f, x + dx, y + dy, s, outline);
        }
    }
    text(f, x, y, s, c);
}

// Word-wraps text (with '\n' breaks) into a column; returns the y under the last line.
int text_wrap(const Font* f, int x, int y, int w, const char* s, uint32_t c) {
    char line_buf[128];
    while(*s) {
        int n = 0, last_space = -1, width = 0;
        while(s[n] && s[n] != '\n' && n < 126) {
            int ch = (unsigned char)s[n];
            if(ch < 32 || ch > 126) ch = '?';
            width += f->glyphs[ch - 32].adv;
            if(s[n] == ' ') last_space = n;
            if(width > w && last_space > 0) {
                n = last_space;
                break;
            }
            n++;
        }
        mem_copy(line_buf, s, (size_t)n);
        line_buf[n] = 0;
        text_shadow(f, x, y, line_buf, c);
        y += f->height;
        s += n;
        if(*s == ' ' || *s == '\n') s++;
    }
    return y;
}

// Text blown up by a whole factor, for logos.
void text_scaled(const Font* f, int x, int y, const char* s, uint32_t c, int k) {
    for(; *s; s++) {
        int ch = (unsigned char)*s;
        if(ch < 32 || ch > 126) ch = '?';
        const Glyph* g = &f->glyphs[ch - 32];
        const uint8_t* bits = f->bits + g->off;
        for(int j = 0; j < g->h * k; j++) {
            for(int i = 0; i < g->w * k; i++) {
                int a = bits[(j / k) * g->w + i / k];
                if(a) px_blend(x + g->x * k + i, y + g->y * k + j, c, a + (a >> 7));
            }
        }
        x += g->adv * k;
    }
}
