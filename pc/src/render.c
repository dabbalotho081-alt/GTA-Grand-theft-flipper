// Drawing the city and everything in it.
#include "gfx.h"

// --- Palette ---------------------------------------------------------------------------------------------

static const uint32_t CAR_COLORS[] = {
    RGB(200, 40, 40),   RGB(40, 90, 190),   RGB(230, 200, 60), RGB(60, 150, 80),  RGB(235, 235, 235),
    RGB(40, 40, 45),    RGB(150, 150, 160), RGB(200, 110, 40), RGB(120, 50, 140), RGB(90, 170, 200),
    RGB(170, 30, 70),   RGB(100, 80, 60),
};
#define CAR_COLOR_COUNT (int)(sizeof(CAR_COLORS) / sizeof(CAR_COLORS[0]))

static const uint32_t ROOFS[] = {
    RGB(150, 72, 58), RGB(118, 118, 124), RGB(86, 86, 92), RGB(168, 150, 112),
    RGB(132, 98, 80), RGB(196, 194, 186), RGB(96, 136, 118), RGB(104, 96, 120),
};

static uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// --- Ground textures (made once) --------------------------------------------------------------------------

#define VARIANTS 4
static uint32_t tex[8][VARIANTS][TILE][TILE];
static bool tex_ready;

static void make_textures(void) {
    static const uint32_t base[8] = {
        RGB(58, 56, 60),    RGB(66, 68, 73),    RGB(86, 88, 93),    RGB(172, 166, 156),
        RGB(78, 142, 64),   RGB(38, 88, 160),   RGB(104, 104, 110), RGB(134, 134, 140),
    };
    static const int noise[8] = {6, 7, 7, 8, 14, 0, 6, 6};
    for(int t = 0; t < 8; t++) {
        for(int v = 0; v < VARIANTS; v++) {
            for(int y = 0; y < TILE; y++) {
                for(int x = 0; x < TILE; x++) {
                    uint32_t h = hash2(x + v * 31 + t * 97, y + v * 17);
                    int n = noise[t] ? (int)(h % (uint32_t)(noise[t] * 2 + 1)) - noise[t] : 0;
                    uint32_t c = shade(base[t], 256 + n * 4);
                    if(t == T_FOOT && (x % 8 == 0 || y % 8 == 0)) c = shade(c, 232); // paving slabs
                    if(t == T_PARK && (h & 31) == 0) c = shade(c, 170); // darker blades
                    if(t == T_PARK && (h & 63) == 1) c = RGB(200, 190, 90); // a flower
                    if(t == T_WATER) {
                        // Soft swell that tiles every 16 pixels.
                        float w = m_sin(2 * PI * (x + 2 * y + v * 5) / 16) + 0.6f * m_sin(2 * PI * (2 * x - y) / 16 + v);
                        c = shade(base[t], 240 + (int)(w * 14));
                    }
                    tex[t][v][y][x] = c;
                }
            }
        }
    }
    tex_ready = true;
}

static inline uint8_t tl(int tx, int ty) {
    return map_tile(tx, ty);
}

static inline bool is_lane(uint8_t t) {
    return t == T_ROAD || t == T_STREET;
}

static void draw_ground_tile(int sx, int sy, int tx, int ty) {
    uint8_t t = tl(tx, ty);
    uint32_t h = hash2(tx, ty);
    if(t == T_WATER) {
        // Two layers of the water texture drifting past each other, with glints.
        int drift = (int)(G.time * 6);
        const uint32_t* a = &tex[T_WATER][0][0][0];
        const uint32_t* b = &tex[T_WATER][1][0][0];
        for(int y = 0; y < TILE; y++) {
            int py = sy + y;
            if((unsigned)py >= SH) continue;
            for(int x = 0; x < TILE; x++) {
                int pxx = sx + x;
                if((unsigned)pxx >= SW) continue;
                uint32_t c = mix(a[((y + drift / 2) & 15) * TILE + ((x + drift) & 15)], b[(y & 15) * TILE + ((x - drift / 2) & 15)], 128);
                int wx = tx * TILE + x, wy = ty * TILE + y;
                if(hash2((wx + drift) >> 2, wy * 3 + (drift >> 3)) % 211 == 0) c = RGB(150, 190, 235);
                fb[py][pxx] = c;
            }
        }
        return;
    }
    const uint32_t* src = &tex[t][h % VARIANTS][0][0];
    for(int y = 0; y < TILE; y++) {
        int py = sy + y;
        if((unsigned)py >= SH) continue;
        for(int x = 0; x < TILE; x++) {
            int pxx = sx + x;
            if((unsigned)pxx < SW) fb[py][pxx] = src[y * TILE + x];
        }
    }
    if(is_lane(t) || t == T_RUNWAY) {
        // Curbs where the road meets pavement, grass or buildings.
        uint32_t curb = RGB(188, 184, 174);
        if(!tile_drivable(tl(tx, ty - 1)) || tl(tx, ty - 1) == T_FOOT) fill_rect(sx, sy, TILE, 1, curb);
        if(!tile_drivable(tl(tx, ty + 1)) || tl(tx, ty + 1) == T_FOOT) fill_rect(sx, sy + TILE - 1, TILE, 1, curb);
        if(!tile_drivable(tl(tx - 1, ty)) || tl(tx - 1, ty) == T_FOOT) fill_rect(sx, sy, 1, TILE, curb);
        if(!tile_drivable(tl(tx + 1, ty)) || tl(tx + 1, ty) == T_FOOT) fill_rect(sx + TILE - 1, sy, 1, TILE, curb);
    }
    if(t == T_ROAD) {
        bool horiz = is_lane(tl(tx - 1, ty)) && is_lane(tl(tx + 1, ty));
        bool vert = is_lane(tl(tx, ty - 1)) && is_lane(tl(tx, ty + 1));
        uint32_t paint = RGB(225, 225, 210);
        if(horiz && !vert && tl(tx, ty + 1) == T_ROAD && tl(tx, ty - 1) != T_ROAD) {
            fill_rect(sx + 2, sy + TILE - 1, 8, 1, paint); // centre line between two lanes
        } else if(vert && !horiz && tl(tx + 1, ty) == T_ROAD && tl(tx - 1, ty) != T_ROAD) {
            fill_rect(sx + TILE - 1, sy + 2, 1, 8, paint);
        } else if(horiz && vert && !is_lane(tl(tx - 1, ty - 1))) {
            for(int i = 1; i < TILE; i += 3) fill_rect(sx + i, sy + 1, 2, 5, paint); // zebra crossing
        }
    }
    if(t == T_RUNWAY && (tx + ty) % 4 == 0) fill_rect(sx + 5, sy + 6, 6, 3, RGB(230, 230, 230));
}

// --- Buildings ------------------------------------------------------------------------------------------
// Roofs are lifted towards the viewer: a point at height h moves away from the screen centre.

#define STOREY 0.045f

static float cx_screen, cy_screen;

static inline V2 lift(float sx, float sy, int h) {
    float k = 1.0f + h * STOREY;
    V2 v = {cx_screen + (sx - cx_screen) * k, cy_screen + (sy - cy_screen) * k};
    return v;
}

static uint32_t roof_color(int tx, int ty) {
    uint32_t h = hash2(tx / 4 + 7, ty / 4 + 3);
    return ROOFS[h % (sizeof(ROOFS) / sizeof(ROOFS[0]))];
}

static void draw_building(int sx, int sy, int tx, int ty, int h) {
    uint32_t roof = roof_color(tx, ty);
    uint32_t wall = shade(roof, 150);
    int hn = building_height(tx, ty - 1), hs = building_height(tx, ty + 1);
    int hw = building_height(tx - 1, ty), he = building_height(tx + 1, ty);
    V2 g00 = {(float)sx, (float)sy}, g10 = {(float)sx + TILE, (float)sy};
    V2 g01 = {(float)sx, (float)sy + TILE}, g11 = {(float)sx + TILE, (float)sy + TILE};
    V2 r00 = lift(g00.x, g00.y, h), r10 = lift(g10.x, g10.y, h);
    V2 r01 = lift(g01.x, g01.y, h), r11 = lift(g11.x, g11.y, h);
    // Walls on the sides facing a lower neighbour, lit from the top left.
    if(hn < h) {
        V2 q[4] = {g00, g10, r10, r00};
        fill_poly(q, 4, shade(wall, 150), 256);
    }
    if(hw < h) {
        V2 q[4] = {g00, r00, r01, g01};
        fill_poly(q, 4, shade(wall, 180), 256);
    }
    if(he < h) {
        V2 q[4] = {g10, g11, r11, r10};
        fill_poly(q, 4, shade(wall, 230), 256);
    }
    if(hs < h) {
        V2 q[4] = {g01, r01, r11, g11};
        fill_poly(q, 4, shade(wall, 256), 256);
        // Window rows on the south face.
        for(int k = 1; k <= h; k++) {
            float t = (k - 0.5f) / (h + 0.0f);
            float ya = g01.y + (r01.y - g01.y) * t;
            float xa = g01.x + (r01.x - g01.x) * t, xb = g11.x + (r11.x - g11.x) * t;
            for(float x = xa + 2; x < xb - 2; x += 4) px(x, ya, RGB(200, 210, 150));
        }
    }
    // The roof.
    int x0 = (int)(r00.x + 0.5f), y0 = (int)(r00.y + 0.5f);
    int x1 = (int)(r11.x + 0.5f), y1 = (int)(r11.y + 0.5f);
    fill_rect(x0, y0, x1 - x0, y1 - y0, roof);
    uint32_t edge = shade(roof, 200);
    if(hn != h) fill_rect(x0, y0, x1 - x0, 1, edge);
    if(hs != h) fill_rect(x0, y1 - 1, x1 - x0, 1, shade(roof, 140));
    if(hw != h) fill_rect(x0, y0, 1, y1 - y0, edge);
    if(he != h) fill_rect(x1 - 1, y0, 1, y1 - y0, shade(roof, 140));
    uint32_t r = hash2(tx * 13, ty * 7);
    if(r % 9 == 0) {
        // An air-conditioning box with its shadow.
        int bx = x0 + 3 + (int)(r >> 8) % 6, by = y0 + 3 + (int)(r >> 12) % 6;
        fill_rect(bx + 1, by + 1, 5, 4, shade(roof, 120));
        fill_rect(bx, by, 5, 4, RGB(205, 205, 210));
    } else if(r % 13 == 1) {
        fill_rect(x0 + 4, y0 + 4, x1 - x0 - 8, 2, shade(roof, 120)); // a skylight
    }
}

// --- Entities ----------------------------------------------------------------------------------------------

static void car_shape(uint8_t model, float* len, float* wid) {
    const GTFCarModel* m = &gtf_car_models[model];
    if(m->kind == GTF_KIND_BOAT) {
        *len = model == GTF_MODEL_PARTYFLOSS ? 22 : 17;
        *wid = model == GTF_MODEL_PARTYFLOSS ? 10 : 8;
    } else if(m->kind == GTF_KIND_BIKE) {
        *len = 10;
        *wid = 4;
    } else if(model == GTF_MODEL_STRETCH || model == GTF_MODEL_KAISERLIMO) {
        *len = 19;
        *wid = 8;
    } else if(model == GTF_MODEL_LIEFERBLITZ || model == GTF_MODEL_BAUHOF || model == GTF_MODEL_STRASSENFEGER) {
        *len = 16;
        *wid = 8;
    } else {
        *len = 14;
        *wid = 7;
    }
}

static void draw_car(const Car* c, int ox, int oy) {
    float x = c->x - ox, y = c->y - oy;
    if(x < -30 || y < -30 || x > SW + 30 || y > SH + 30) return;
    float len, wid;
    car_shape(c->model, &len, &wid);
    float ca = m_cos(c->a), sa = m_sin(c->a);
    uint32_t body = c->police ? RGB(235, 235, 240) : CAR_COLORS[c->color % CAR_COLOR_COUNT];
    if(c->health <= 0) body = RGB(45, 42, 40); // burnt out
    if(c->tank) {
        // Tracks, hull, then the turret and gun turned towards the player.
        float ta = m_atan2(G.p.y - c->y, G.p.x - c->x);
        fill_rotated(x + 2, y + 2, 20, 13, c->a, RGB(0, 0, 0), 90);
        fill_rotated(x, y, 20, 13, c->a, RGB(35, 38, 30), 256);
        fill_rotated(x, y, 18, 9, c->a, c->health > 0 ? RGB(85, 98, 60) : RGB(45, 42, 40), 256);
        line((int)x, (int)y, (int)(x + m_cos(ta) * 14), (int)(y + m_sin(ta) * 14), RGB(40, 46, 30));
        line((int)x + 1, (int)y, (int)(x + 1 + m_cos(ta) * 14), (int)(y + m_sin(ta) * 14), RGB(40, 46, 30));
        fill_circle(x, y, 4.5f, RGB(70, 82, 50), 256);
        fill_circle(x - 1, y - 1, 2, RGB(100, 115, 75), 256);
        return;
    }
    if(gtf_car_models[c->model].kind == GTF_KIND_BOAT) {
        // A wake behind it when it moves, a pointed hull, a deck and a cabin.
        float sp = m_abs(c->vx) + m_abs(c->vy);
        if(sp > 10) fill_rotated(x - ca * len * 0.7f, y - sa * len * 0.7f, len * 0.7f, wid * 0.8f, c->a, RGB(220, 235, 250), 90);
        float bob = m_sin(G.time * 3 + c->x) * 0.6f;
        V2 hull[5] = {
            {x + ca * len * 0.6f, y + sa * len * 0.6f + bob},
            {x + ca * len * 0.2f - sa * wid / 2, y + sa * len * 0.2f + ca * wid / 2 + bob},
            {x - ca * len / 2 - sa * wid / 2, y - sa * len / 2 + ca * wid / 2 + bob},
            {x - ca * len / 2 + sa * wid / 2, y - sa * len / 2 - ca * wid / 2 + bob},
            {x + ca * len * 0.2f + sa * wid / 2, y + sa * len * 0.2f - ca * wid / 2 + bob},
        };
        fill_poly(hull, 5, c->health > 0 ? RGB(245, 245, 240) : RGB(45, 42, 40), 256);
        fill_rotated(x - ca * 1, y - sa * 1 + bob, len * 0.45f, wid * 0.6f, c->a, body, 256);
        fill_rotated(x + ca * 1.5f, y + sa * 1.5f + bob, len * 0.12f, wid * 0.5f, c->a, RGB(60, 80, 110), 256);
        return;
    }
    fill_rotated(x + 2, y + 2, len, wid, c->a, RGB(0, 0, 0), 90); // shadow
    if(gtf_car_models[c->model].kind == GTF_KIND_BIKE) {
        fill_rotated(x, y, len, 2, c->a, RGB(30, 30, 30), 256);
        fill_rotated(x, y, len * 0.5f, wid, c->a, body, 256);
        fill_circle(x - ca * 1, y - sa * 1, 1.8f, RGB(60, 60, 60), 256);
        return;
    }
    fill_rotated(x, y, len, wid, c->a, shade(body, 170), 256);
    fill_rotated(x, y, len - 1, wid - 1.5f, c->a, body, 256);
    // Windscreen, roof and rear window.
    fill_rotated(x + ca * len * 0.17f, y + sa * len * 0.17f, len * 0.16f, wid - 2, c->a, RGB(60, 80, 110), 256);
    fill_rotated(x - ca * len * 0.08f, y - sa * len * 0.08f, len * 0.30f, wid - 2.5f, c->a, shade(body, 220), 256);
    fill_rotated(x - ca * len * 0.30f, y - sa * len * 0.30f, len * 0.10f, wid - 2.5f, c->a, RGB(60, 80, 110), 256);
    // Lights.
    float fx = x + ca * (len / 2 - 0.8f), fy = y + sa * (len / 2 - 0.8f);
    float bx = x - ca * (len / 2 - 0.8f), by = y - sa * (len / 2 - 0.8f);
    float nx = -sa * (wid / 2 - 1.2f), ny = ca * (wid / 2 - 1.2f);
    px((int)(fx + nx), (int)(fy + ny), RGB(255, 250, 210));
    px((int)(fx - nx), (int)(fy - ny), RGB(255, 250, 210));
    px((int)(bx + nx), (int)(by + ny), RGB(220, 30, 30));
    px((int)(bx - nx), (int)(by - ny), RGB(220, 30, 30));
    if(c->police) {
        bool flash = c->driver == DRIVER_COP && G.p.wanted > 0 && ((int)(G.time * 6) & 1);
        fill_rotated(x - ca * len * 0.08f, y - sa * len * 0.08f, 2, wid - 2, c->a, RGB(20, 40, 120), 256);
        uint32_t l = flash ? RGB(255, 40, 40) : RGB(60, 120, 255);
        fill_circle(x - ca * len * 0.08f + nx * 0.6f, y - sa * len * 0.08f + ny * 0.6f, 1.2f, l, 256);
        fill_circle(x - ca * len * 0.08f - nx * 0.6f, y - sa * len * 0.08f - ny * 0.6f, 1.2f,
                    flash ? RGB(60, 120, 255) : RGB(255, 40, 40), 256);
    }
}

static void draw_ped(float x, float y, float a, uint32_t shirt, uint32_t skin, float anim, bool dead, bool hero) {
    if(x < -10 || y < -10 || x > SW + 10 || y > SH + 10) return;
    if(dead) {
        fill_circle(x, y, 5, RGB(130, 20, 20), 150);
        fill_rotated(x, y, 8, 4, a, shirt, 256);
        fill_circle(x + m_cos(a) * 4, y + m_sin(a) * 4, 2.1f, skin, 256);
        return;
    }
    float ca = m_cos(a), sa = m_sin(a);
    float step = m_sin(anim * 10) * 2.2f;
    fill_circle(x + 1.5f, y + 1.5f, 3.8f, RGB(0, 0, 0), 80);
    if(hero) fill_circle(x, y, 5.2f, RGB(15, 15, 15), 140);
    // Feet swing forwards and back as they walk.
    fill_circle(x + ca * step - sa * 1.6f, y + sa * step + ca * 1.6f, 1.3f, RGB(40, 40, 40), 256);
    fill_circle(x - ca * step + sa * 1.6f, y - sa * step - ca * 1.6f, 1.3f, RGB(40, 40, 40), 256);
    fill_rotated(x, y, 4.2f, 7, a, shade(shirt, 190), 256);
    fill_rotated(x, y, 3.2f, 6, a, shirt, 256);
    fill_circle(x + ca * 0.5f, y + sa * 0.5f, 2.3f, skin, 256);
    fill_circle(x - ca * 0.3f, y - sa * 0.3f, 1.6f, RGB(50, 35, 25), 256); // hair
}

static void draw_star(float cx, float cy, float r, uint32_t c) {
    V2 p[10];
    for(int i = 0; i < 10; i++) {
        float a = -PI / 2 + i * PI / 5, rr = i % 2 ? r * 0.45f : r;
        p[i].x = cx + m_cos(a) * rr;
        p[i].y = cy + m_sin(a) * rr;
    }
    // Draw as five triangles from the centre (the star isn't convex).
    for(int i = 0; i < 10; i++) {
        V2 t[3] = {{cx, cy}, p[i], p[(i + 1) % 10]};
        fill_poly(t, 3, c, 256);
    }
}

// --- The world --------------------------------------------------------------------------------------------

void render_world(void) {
    if(!tex_ready) make_textures();
    int ox = (int)(G.cam_x - SW / 2), oy = (int)(G.cam_y - SH / 2);
    if(G.shake > 0) {
        ox += rng_range(-2, 2);
        oy += rng_range(-2, 2);
    }
    cx_screen = SW / 2.0f;
    cy_screen = SH / 2.0f;
    int tx0 = ox / TILE - 1, ty0 = oy / TILE - 1;
    int tx1 = (ox + SW) / TILE + 1, ty1 = (oy + SH) / TILE + 1;

    for(int ty = ty0; ty <= ty1; ty++) {
        for(int tx = tx0; tx <= tx1; tx++) {
            uint8_t t = tl(tx, ty);
            if(t == T_BUILDING) {
                fill_rect(tx * TILE - ox, ty * TILE - oy, TILE, TILE, RGB(48, 46, 50));
            } else {
                draw_ground_tile(tx * TILE - ox, ty * TILE - oy, tx, ty);
            }
        }
    }

    // Decals: scorch marks, blood, skid marks.
    for(int i = 0; i < MAX_PARTS; i++) {
        const Particle* p = &G.parts[i];
        if(!p->active) continue;
        int a = (int)(256 * p->life / p->max);
        if(p->type == P_SCORCH) fill_circle(p->x - ox, p->y - oy, 9, RGB(20, 18, 16), a * 3 / 4);
        if(p->type == P_BLOOD) fill_circle(p->x - ox, p->y - oy, 3, RGB(120, 10, 10), a);
        if(p->type == P_SKID) fill_circle(p->x - ox, p->y - oy, 1.2f, RGB(25, 25, 25), a / 2);
    }

    // Pickups.
    for(int i = 0; i < MAX_PICKUPS; i++) {
        const Pickup* u = &G.pickups[i];
        if(!u->active || u->respawn > 0) continue;
        float x = u->x - ox, y = u->y - oy - (m_sin(G.time * 4 + i) + 1) * 1.5f;
        if(x < -10 || y < -10 || x > SW + 10 || y > SH + 10) continue;
        fill_circle(x + 2, y + 6, 4, RGB(0, 0, 0), 70);
        uint32_t c = u->type == PU_WEAPON ? RGB(240, 200, 60) : u->type == PU_HEALTH ? RGB(230, 60, 60) :
                     u->type == PU_ARMOR  ? RGB(70, 140, 240) : u->type == PU_BRIBE ? RGB(250, 230, 90) :
                                            RGB(180, 120, 70);
        fill_rect((int)x - 5, (int)y - 5, 11, 11, RGB(20, 20, 24));
        fill_rect((int)x - 4, (int)y - 4, 9, 9, c);
        if(u->type == PU_HEALTH) {
            fill_rect((int)x - 1, (int)y - 3, 3, 7, RGB(255, 255, 255));
            fill_rect((int)x - 3, (int)y - 1, 7, 3, RGB(255, 255, 255));
        } else if(u->type == PU_BRIBE) {
            draw_star(x, y, 4, RGB(40, 40, 40));
        } else if(u->type == PU_WEAPON) {
            fill_rect((int)x - 3, (int)y - 1, 6, 2, RGB(30, 30, 30));
            fill_rect((int)x - 3, (int)y, 2, 3, RGB(30, 30, 30));
        } else if(u->type == PU_ARMOR) {
            fill_rect((int)x - 2, (int)y - 3, 5, 6, RGB(230, 240, 255));
        } else {
            frame_rect((int)x - 3, (int)y - 3, 7, 7, RGB(90, 60, 30));
        }
    }

    // Shop signs: Spaetis to rob ($), Lack & Go ("spray can") and hospitals.
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        uint8_t t = gtf_shops[i].type;
        if(t != 1 && t != 2) continue;
        float sx = gtf_shops[i].tx * TILE - ox, sy = gtf_shops[i].ty * TILE - oy;
        if(sx < -60 || sy < -60 || sx > SW + 60 || sy > SH + 60) continue;
        float x, y;
        shop_xy(i, &x, &y);
        x -= ox;
        y -= oy;
        bool closed = G.shop_cool[i] > 0;
        uint32_t c = t == 1 ? RGB(80, 200, 110) : RGB(240, 120, 200);
        if(closed) c = RGB(110, 110, 110);
        int pulse = 120 + (int)(m_sin(G.time * 3 + i) * 60);
        fill_circle(x, y, 7, c, pulse / 2);
        frame_rect((int)x - 6, (int)y - 6, 13, 13, c);
        text(&font_bold, (int)x - 3, (int)y - 7, t == 1 ? "$" : "P", c);
    }

    // People, then vehicles.
    for(int i = 0; i < MAX_PEDS; i++) {
        const Ped* p = &G.peds[i];
        if(!p->active) continue;
        uint32_t shirt = p->kind == PED_COP ? RGB(30, 45, 110) : p->kind == PED_TARGET ? RGB(200, 30, 30) :
                                              CAR_COLORS[(p->look * 5 + 3) % CAR_COLOR_COUNT];
        uint32_t skin = (p->look & 3) == 0 ? RGB(120, 80, 55) : (p->look & 3) == 1 ? RGB(235, 195, 160) : RGB(200, 150, 110);
        draw_ped(p->x - ox, p->y - oy, p->a, shirt, skin, p->anim, p->health <= 0, false);
        if(p->kind == PED_COP && p->health > 0) fill_circle(p->x - ox + m_cos(p->a) * 0.4f, p->y - oy + m_sin(p->a) * 0.4f, 2.2f, RGB(20, 25, 60), 256);
    }
    if(G.p.car < 0 && G.state != S_TITLE) {
        draw_ped(G.p.x - ox, G.p.y - oy, G.p.a, RGB(250, 200, 30), RGB(225, 180, 140), G.p.anim, G.p.health <= 0, true);
        if(G.p.weapon != W_FIST && G.p.health > 0) {
            float ca = m_cos(G.p.a), sa = m_sin(G.p.a);
            line((int)(G.p.x - ox + ca * 2 - sa * 2), (int)(G.p.y - oy + sa * 2 + ca * 2), (int)(G.p.x - ox + ca * 7 - sa * 2), (int)(G.p.y - oy + sa * 7 + ca * 2), RGB(25, 25, 25));
        }
    }
    for(int i = 0; i < MAX_CARS; i++) {
        if(G.cars[i].active) draw_car(&G.cars[i], ox, oy);
    }

    // Bullets.
    for(int i = 0; i < MAX_BULLETS; i++) {
        const Bullet* b = &G.bullets[i];
        if(!b->active) continue;
        if(b->weapon == W_ROCKET) {
            fill_circle(b->x - ox, b->y - oy, 2, RGB(80, 80, 80), 256);
            fill_circle(b->x - ox - b->vx * 0.01f, b->y - oy - b->vy * 0.01f, 1.5f, RGB(255, 160, 40), 256);
        } else {
            line((int)(b->x - ox), (int)(b->y - oy), (int)(b->x - ox - b->vx * 0.012f), (int)(b->y - oy - b->vy * 0.012f), RGB(255, 240, 150));
        }
    }

    // Buildings and trees go over everything on the ground, lowest first.
    for(int level = 1; level <= 7; level++) {
        for(int ty = ty0; ty <= ty1; ty++) {
            for(int tx = tx0; tx <= tx1; tx++) {
                if(tl(tx, ty) != T_BUILDING) continue;
                if(building_height(tx, ty) != level) continue;
                draw_building(tx * TILE - ox, ty * TILE - oy, tx, ty, level);
            }
        }
        if(level == 1) {
            for(int ty = ty0; ty <= ty1; ty++) {
                for(int tx = tx0; tx <= tx1; tx++) {
                    if(tl(tx, ty) != T_PARK) continue;
                    uint32_t h = hash2(tx * 7 + 1, ty * 11 + 5);
                    if(h % 3) continue;
                    float x = tx * TILE - ox + 4 + (h >> 8) % 8, y = ty * TILE - oy + 4 + (h >> 12) % 8;
                    fill_circle(x + 2, y + 3, 6, RGB(0, 0, 0), 70);
                    fill_circle(x, y, 6, RGB(40, 100, 45), 256);
                    fill_circle(x - 1.5f, y - 1.5f, 3.5f, RGB(70, 140, 60), 256);
                }
            }
        }
    }

    // Smoke, fire, sparks and flashes above the roofs.
    for(int i = 0; i < MAX_PARTS; i++) {
        const Particle* p = &G.parts[i];
        if(!p->active) continue;
        float t = p->life / p->max, x = p->x - ox, y = p->y - oy;
        switch(p->type) {
        case P_SMOKE:
            fill_circle(x, y, 2 + (1 - t) * 6, RGB(90, 90, 90), (int)(t * 140));
            break;
        case P_FIRE:
            fill_circle(x, y, 1.5f + t * 3, t > 0.5f ? RGB(255, 220, 90) : RGB(240, 90, 30), (int)(t * 256));
            break;
        case P_SPARK:
            px((int)x, (int)y, RGB(255, 240, 160));
            break;
        case P_FLASH:
            fill_circle(x, y, 4 + (1 - t) * 26, RGB(255, 230, 150), (int)(t * 200));
            break;
        case P_WATER:
            fill_circle(x, y, 1.5f, RGB(200, 230, 255), (int)(t * 256));
            break;
        default:
            break;
        }
    }

    // The police helicopter, rotor and all.
    if(G.heli.active) {
        float x = G.heli.x - ox, y = G.heli.y - oy;
        fill_rotated(x + 12, y + 18, 18, 7, G.heli.a, RGB(0, 0, 0), 80);
        fill_rotated(x - m_cos(G.heli.a) * 9, y - m_sin(G.heli.a) * 9, 12, 2, G.heli.a, RGB(30, 40, 90), 256);
        fill_rotated(x, y, 14, 8, G.heli.a, RGB(30, 40, 90), 256);
        fill_rotated(x + m_cos(G.heli.a) * 3, y + m_sin(G.heli.a) * 3, 4, 6, G.heli.a, RGB(120, 170, 220), 256);
        float r = G.time * 30;
        fill_rotated(x, y, 30, 1.5f, r, RGB(20, 20, 20), 180);
        fill_rotated(x, y, 30, 1.5f, r + PI / 2, RGB(20, 20, 20), 180);
    }
}

// --- HUD helpers shared with the HUD file --------------------------------------------------------------

void hud_star(float cx, float cy, float r, uint32_t c) {
    draw_star(cx, cy, r, c);
}
