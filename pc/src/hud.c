// The HUD over the city, and every menu and screen.
#include "gfx.h"
#include "render3d.h"

#define C_WHITE RGB(245, 245, 240)
#define C_GREY RGB(160, 160, 165)
#define C_DARK RGB(12, 12, 16)
#define C_MONEY RGB(120, 215, 110)
#define C_PINK RGB(255, 70, 160)
#define C_GOLD RGB(255, 200, 60)
#define C_RED RGB(230, 60, 55)
#define C_BLUE RGB(80, 150, 255)

static const uint32_t MINI[TILE_TYPES] = {
    RGB(58, 56, 62),  RGB(160, 158, 150), RGB(124, 124, 122), RGB(96, 94, 92),
    RGB(62, 118, 60), RGB(52, 92, 150),   RGB(130, 130, 130), RGB(105, 105, 108),
    RGB(100, 80, 64), RGB(86, 84, 82),    RGB(44, 92, 50),    RGB(200, 185, 140),
};
// The city map: lighter, like a paper map.
static const uint32_t PAPER[TILE_TYPES] = {
    RGB(150, 140, 150), RGB(255, 236, 180), RGB(250, 250, 246), RGB(214, 210, 204),
    RGB(170, 214, 150), RGB(130, 180, 230), RGB(170, 170, 176), RGB(200, 200, 204),
    RGB(150, 120, 104), RGB(226, 222, 214), RGB(132, 186, 120), RGB(240, 226, 180),
};
#define C_ROUTE_WP RGB(200, 90, 255)
#define C_ROUTE_MISSION RGB(255, 200, 60)

static uint32_t route_colour(void) {
    int k = NAV_WAYPOINT;
    nav_active(&k, NULL, NULL);
    return k == NAV_WAYPOINT ? C_ROUTE_WP : C_ROUTE_MISSION;
}

static void panel(int x, int y, int w, int h) {
    blend_rect(x, y, w, h, C_DARK, 170);
}

// A navigation arrow: a pointed head with a notch at the back, pointing along angle a, with a
// dark outline so it shows on any background.
static void nav_arrow(float cx, float cy, float a, float size, uint32_t fill) {
    for(int pass = 0; pass < 2; pass++) {
        float k = pass ? size : size + 1.6f;
        uint32_t c = pass ? fill : RGB(12, 12, 16);
        float ca = m_cos(a), sa = m_sin(a);
        V2 tip = {cx + ca * k, cy + sa * k};
        V2 left = {cx + m_cos(a + 2.45f) * k * 0.85f, cy + m_sin(a + 2.45f) * k * 0.85f};
        V2 right = {cx + m_cos(a - 2.45f) * k * 0.85f, cy + m_sin(a - 2.45f) * k * 0.85f};
        V2 notch = {cx - ca * k * 0.3f, cy - sa * k * 0.3f};
        V2 t1[3] = {tip, left, notch}, t2[3] = {tip, notch, right};
        fill_poly(t1, 3, c, 256);
        fill_poly(t2, 3, c, 256);
    }
}

static float player_heading(void) {
    return G.p.car >= 0 ? G.cars[G.p.car].a : G.p.a;
}

static void fmt_time(char* buf, int secs) {
    char* e = fmt_int(buf, secs / 60);
    *e++ = ':';
    *e++ = (char)('0' + (secs % 60) / 10);
    *e++ = (char)('0' + secs % 10);
    *e = 0;
}

// --- Radar ---------------------------------------------------------------------------------------------------

#define RADAR_R 40
#define RADAR_X (10 + RADAR_R)
#define RADAR_Y (SH - 10 - RADAR_R)

#define RADAR_TILES 1.0f // map tiles per layout pixel

// Map offset (in tiles) to radar pixels, turned so that up is the way the camera looks.
static void radar_xy(float dx, float dy, float* rx, float* ry) {
    float yaw = render3d_yaw(), c = m_cos(yaw), s = m_sin(yaw);
    float f = dx * c + dy * s, r = -dx * s + dy * c;
    *rx = r / RADAR_TILES;
    *ry = -f / RADAR_TILES;
}

static void radar_blip(float wx, float wy, uint32_t c, int size, bool clamp) {
    float rx, ry;
    radar_xy((wx - G.p.x) / TILE, (wy - G.p.y) / TILE, &rx, &ry);
    float d = m_sqrt(rx * rx + ry * ry);
    if(d > RADAR_R - 3) {
        if(!clamp) return;
        rx *= (RADAR_R - 3) / d;
        ry *= (RADAR_R - 3) / d;
    }
    fill_circle(RADAR_X + rx, RADAR_Y + ry, size / 2.0f + 1, C_DARK, 256);
    fill_circle(RADAR_X + rx, RADAR_Y + ry, size / 2.0f, c, 256);
}

static void draw_radar(void) {
    float yaw = render3d_yaw(), c = m_cos(yaw), s = m_sin(yaw);
    int R = RADAR_R * UI_S, cx = RADAR_X * UI_S, cy = RADAR_Y * UI_S;
    float step = RADAR_TILES / UI_S;
    for(int y = -R; y <= R; y++) {
        for(int x = -R; x <= R; x++) {
            int d2 = x * x + y * y;
            if(d2 > R * R) continue;
            uint32_t col;
            if(d2 > (R - 4) * (R - 4)) {
                col = RGB(15, 15, 18);
            } else {
                float f = -y * step, r = x * step;
                float tx = G.p.x / TILE + f * c - r * s, ty = G.p.y / TILE + f * s + r * c;
                col = MINI[map_tile((int)tx, (int)ty) % TILE_TYPES];
            }
            hpx_blend(cx + x, cy + y, col, 215);
        }
    }
    // The GPS route.
    int from;
    const int16_t *px, *py;
    int n = nav_path(&from, &px, &py);
    if(n) {
        uint32_t rc = route_colour();
        float lx = 0, ly = 0;
        bool have = false;
        for(int i = from; i < n; i++) {
            float rx, ry;
            radar_xy((nav_cell_x(px[i]) - G.p.x) / TILE, (nav_cell_x(py[i]) - G.p.y) / TILE, &rx, &ry);
            if(rx * rx + ry * ry > (RADAR_R - 4) * (RADAR_R - 4)) break;
            if(have) {
                float dx = rx - lx, dy = ry - ly, len = m_sqrt(dx * dx + dy * dy);
                fill_rotated(RADAR_X + (lx + rx) / 2, RADAR_Y + (ly + ry) / 2, len + 1.2f, 1.8f, m_atan2(dy, dx), rc, 256);
            }
            lx = rx;
            ly = ry;
            have = true;
        }
        int k;
        float wx, wy;
        if(nav_active(&k, &wx, &wy)) radar_blip(wx, wy, rc, 5, true);
    }
    for(int i = 0; i < MAX_CARS; i++) {
        const Car* car = &G.cars[i];
        if(!car->active || i == G.p.car) continue;
        if(car->driver == DRIVER_COP || car->tank) radar_blip(car->x, car->y, ((int)(G.time * 4) & 1) ? C_RED : C_BLUE, 3, false);
    }
    for(int i = 0; i < MAX_PEDS; i++) {
        const Ped* p = &G.peds[i];
        if(p->active && p->health > 0 && p->kind == PED_TARGET) radar_blip(p->x, p->y, C_RED, 3, true);
    }
    if(G.heli.active) radar_blip(G.heli.x, G.heli.y, C_BLUE, 4, false);
    if(G.has_target && G.mode == MODE_STORY) radar_blip(G.tx, G.ty, C_GOLD, 5, true);
    // The player: an arrow pointing the way you're heading, relative to the camera.
    nav_arrow(RADAR_X, RADAR_Y, player_heading() - yaw - PI / 2, 6, C_WHITE);
    // North on the rim.
    float nx, ny;
    radar_xy(0, -1, &nx, &ny);
    float nl = m_sqrt(nx * nx + ny * ny);
    nx = nx / nl * (RADAR_R - 1);
    ny = ny / nl * (RADAR_R - 1);
    fill_circle(RADAR_X + nx, RADAR_Y + ny, 5, C_DARK, 256);
    text(&font_small, (int)(RADAR_X + nx) - 3, (int)(RADAR_Y + ny) - 6, "N", C_WHITE);
}

// The objective: a label over it on screen, or an arrow at the edge pointing the way.
static void draw_objective_marker(void) {
    if(G.mode != MODE_STORY || !G.has_target) return;
    char buf[16];
    float dist = m_sqrt((G.tx - G.p.x) * (G.tx - G.p.x) + (G.ty - G.p.y) * (G.ty - G.p.y)) * UNIT_M;
    char* e = fmt_int(buf, (long)dist);
    str_cat(e, "m");
    float sx, sy;
    bool front = render3d_project(G.tx, G.ty, ground_height(G.tx, G.ty) + 120, &sx, &sy);
    if(front && sx > 12 && sy > 24 && sx < SW - 12 && sy < SH - 30) {
        float b = sy - 4 - m_abs(m_sin(G.time * 4)) * 4;
        V2 tri[3] = {{sx, b + 7}, {sx - 6, b - 1}, {sx + 6, b - 1}};
        fill_poly(tri, 3, C_DARK, 200);
        V2 tri2[3] = {{sx, b + 5}, {sx - 4.5f, b}, {sx + 4.5f, b}};
        fill_poly(tri2, 3, C_GOLD, 256);
        text_center(&font_small, (int)sx, (int)b - 14, buf, C_GOLD);
        return;
    }
    // Which way to turn: the angle from the camera's heading to the target.
    float rel = m_atan2(G.ty - G.p.y, G.tx - G.p.x) - render3d_yaw();
    float dx = m_sin(rel), dy = -m_cos(rel), a = m_atan2(dy, dx);
    float kx = dx ? (SW / 2 - 22) / m_abs(dx) : 1e9f, ky = dy ? (SH / 2 - 30) / m_abs(dy) : 1e9f;
    float k = kx < ky ? kx : ky;
    float ex = SW / 2 + dx * k, ey = SH / 2 + dy * k;
    V2 tri[3] = {
        {ex + m_cos(a) * 9, ey + m_sin(a) * 9},
        {ex + m_cos(a + 2.4f) * 8, ey + m_sin(a + 2.4f) * 8},
        {ex + m_cos(a - 2.4f) * 8, ey + m_sin(a - 2.4f) * 8},
    };
    fill_poly(tri, 3, C_GOLD, 240);
    text_center(&font_small, (int)ex, (int)ey + (ey < SH / 2 ? 10 : -22), buf, C_GOLD);
}

static void bar(int x, int y, int w, int value, uint32_t c) {
    fill_rect(x, y, w, 5, C_DARK);
    fill_rect(x + 1, y + 1, (w - 2) * (value < 0 ? 0 : value > 100 ? 100 : value) / 100, 3, c);
}

void render_hud(void) {
    char buf[96];
    draw_objective_marker();

    // Top left: weapon, health and armor.
    panel(6, 6, 104, 34);
    const char* wname = weapon_name(G.p.weapon);
    text_shadow(&font_bold, 11, 8, wname, C_WHITE);
    if(G.p.weapon != 0) {
        fmt_int(buf, G.p.ammo[G.p.weapon]);
        text_shadow(&font_bold, 104 - text_width(&font_bold, buf), 8, buf, C_GOLD);
    }
    bar(10, 24, 96, G.p.health, G.p.hurt > 0 && ((int)(G.time * 20) & 1) ? C_WHITE : C_RED);
    if(G.p.armor > 0) bar(10, 31, 96, G.p.armor, C_BLUE);

    // Top right: money and the wanted level.
    fmt_money(buf, G.p.money);
    int mw = text_width(&font_big, buf);
    text_outline(&font_big, SW - 10 - mw, 4, buf, C_MONEY, C_DARK);
    for(int i = 0; i < 5; i++) {
        float cx = SW - 14 - (4 - i) * 15, cy = 40;
        bool lit = i < G.p.wanted;
        bool flash = lit && G.p.wanted_cool > 5 && ((int)(G.time * 4) & 1);
        draw_star(cx + 1, cy + 1, 6.5f, C_DARK);
        draw_star(cx, cy, 6, lit && !flash ? C_GOLD : RGB(70, 70, 75));
    }

    // Mission timer.
    if(G.mode == MODE_STORY && G.step_time > 0) {
        fmt_time(buf, (int)G.step_time + 1);
        uint32_t c = G.step_time < 10 && ((int)(G.time * 4) & 1) ? C_RED : C_WHITE;
        text_outline(&font_big, SW / 2 - text_width(&font_big, buf) / 2, 6, buf, c, C_DARK);
    }

    // Radio banner.
    if(G.radio_banner > 0 && G.p.car >= 0) {
        const char* name = audio_station_name(G.station);
        int y = G.step_time > 0 ? 34 : 8;
        text_outline(&font_bold, SW / 2 - text_width(&font_bold, name) / 2, y, name, C_PINK, C_DARK);
        if(G.station >= 0) {
            const char* np = audio_now_playing(G.station);
            text_center(&font_small, SW / 2, y + 15, np, C_WHITE);
        }
    }

    draw_radar();
    // The street you're on, over the radar, and the GPS's next instruction above it.
    const char* street = street_name((int)(G.p.x / TILE), (int)(G.p.y / TILE));
    static char last_street[48];
    if(street[0]) {
        int i = 0;
        for(; street[i] && i < 47; i++) last_street[i] = street[i];
        last_street[i] = 0;
    }
    if(last_street[0]) text_outline(&font_small, 10, RADAR_Y - RADAR_R - 14, last_street, C_WHITE, C_DARK);
    float metres, total;
    const char* onto;
    int turn = nav_next(&metres, &onto, &total);
    if(turn != NAV_NONE) {
        int py0 = RADAR_Y - RADAR_R - 48;
        panel(6, py0, 190, 32);
        uint32_t rc = route_colour();
        // An arrow: up, bent left or right, or a flag for the destination.
        float ax = 22, ay = py0 + 16;
        if(turn == NAV_ARRIVE) {
            fill_rect((int)ax - 1, (int)ay - 9, 2, 18, rc);
            V2 flag[3] = {{ax + 1, ay - 9}, {ax + 10, ay - 5}, {ax + 1, ay - 1}};
            fill_poly(flag, 3, rc, 256);
        } else {
            float dir = turn == NAV_LEFT ? -PI / 2 : turn == NAV_RIGHT ? 0 : -PI / 4;
            fill_rotated(ax, ay + 4, 9, 3, -PI / 2, rc, 256);
            float hx = ax + (turn == NAV_LEFT ? -3 : turn == NAV_RIGHT ? 3 : 0), hy = ay - 2;
            float ca = m_cos(dir + (turn == NAV_STRAIGHT ? -PI / 4 : 0)), sa = m_sin(dir + (turn == NAV_STRAIGHT ? -PI / 4 : 0));
            fill_rotated(hx - ca * 2, hy - sa * 2, 7, 3, m_atan2(sa, ca), rc, 256);
            V2 head[3] = {{hx + ca * 5, hy + sa * 5}, {hx - sa * 4, hy + ca * 4}, {hx + sa * 4, hy - ca * 4}};
            fill_poly(head, 3, rc, 256);
        }
        char* e = buf;
        buf[0] = 0;
        long m = (long)metres;
        if(m >= 1000) {
            e = fmt_int(buf, m / 1000);
            *e++ = '.';
            *e++ = (char)('0' + (m % 1000) / 100);
            *e = 0;
            str_cat(e, " km");
        } else {
            e = fmt_int(buf, (m / 10) * 10);
            str_cat(e, " m");
        }
        text_shadow(&font_bold, 36, py0 + 2, buf, C_WHITE);
        const char* what = turn == NAV_ARRIVE ? "to your destination" : turn == NAV_LEFT ? "turn left" : turn == NAV_RIGHT ? "turn right" : "straight on";
        text_shadow(&font_small, 36 + text_width(&font_bold, buf) + 5, py0 + 3, what, C_GREY);
        if(turn != NAV_ARRIVE && onto[0]) {
            char line_buf[64] = "onto ";
            str_cat(line_buf, onto);
            text_shadow(&font_small, 36, py0 + 17, line_buf, rc);
        } else if(turn == NAV_ARRIVE) {
            text_shadow(&font_small, 36, py0 + 17, "Follow the line on the radar", rc);
        }
    }

    // Bottom right: the district, and the car with its speed.
    int by = SH - 10;
    if(G.p.car >= 0) {
        const Car* c = &G.cars[G.p.car];
        int kmh = (int)(m_sqrt(c->vx * c->vx + c->vy * c->vy) * UNIT_M * 3.6f);
        char* e = fmt_int(buf, kmh);
        str_cat(e, " km/h");
        by -= 16;
        text_outline(&font_bold, SW - 10 - text_width(&font_bold, buf), by, buf, C_WHITE, C_DARK);
        by -= 14;
        const char* name = gtf_car_models[c->model].name;
        text_outline(&font_small, SW - 10 - text_width(&font_small, name), by, name, C_GREY, C_DARK);
        int hp = c->health / 10;
        bar(SW - 70, by - 8, 60, hp, hp < 30 ? C_RED : RGB(220, 180, 60));
        by -= 8;
    }
    if(G.area && G.area_time > 0) {
        by -= 24;
        int a = G.area_time < 0.5f ? (int)(G.area_time * 512) : 256;
        int w = text_width(&font_big, G.area);
        if(a > 200) text_outline(&font_big, SW - 10 - w, by, G.area, RGB(255, 230, 120), C_DARK);
    }

    // Bottom centre: the objective, and messages above it.
    const char* obj = story_objective();
    int y = SH - 24;
    if(obj) {
        int w = text_width(&font_bold, obj) + 16;
        panel(SW / 2 - w / 2, y - 2, w, 17);
        text_shadow(&font_bold, SW / 2 - w / 2 + 8, y, obj, C_GOLD);
        y -= 22;
    }
    if(G.msg_time > 0) {
        int w = text_width(&font_bold, G.msg);
        text_outline(&font_bold, SW / 2 - w / 2, y, G.msg, C_WHITE, C_DARK);
    }
    // Holding up a shop.
    if(G.rob_hold > 0) {
        panel(SW / 2 - 52, SH / 2 + 26, 104, 12);
        fill_rect(SW / 2 - 50, SH / 2 + 28, (int)(100 * G.rob_hold / 3.0f), 8, C_MONEY);
    }
    if(G.p.busted > 0.2f) {
        text_center(&font_bold, SW / 2, SH / 2 + 26, "The cops are cuffing you! Move!", C_BLUE);
    }
    // Hint when a car is close enough to get in.
    if(G.p.car < 0 && G.p.health > 0) {
        for(int i = 0; i < MAX_CARS; i++) {
            const Car* c = &G.cars[i];
            if(!c->active || c->health <= 0) continue;
            float dx = c->x - G.p.x, dy = c->y - G.p.y;
            if(dx * dx + dy * dy < 18 * 18) {
                text_center(&font_small, SW / 2, SH / 2 - 30, "E: get in", C_WHITE);
                break;
            }
        }
    }
}

// --- City map --------------------------------------------------------------------------------------------

#define OVERVIEW 4 // tiles per pixel of the whole-city picture
#define OV_W (MAP_W / OVERVIEW)
#define OV_H (MAP_H / OVERVIEW)
static uint32_t overview[OV_H][OV_W];
static bool overview_ready;

// Each overview pixel is a 4x4 block: roads win so they stay joined up, then whatever covers most.
static void make_overview(void) {
    for(int y = 0; y < OV_H; y++) {
        for(int x = 0; x < OV_W; x++) {
            int count[TILE_TYPES] = {0};
            for(int j = 0; j < OVERVIEW; j++) {
                for(int i = 0; i < OVERVIEW; i++) count[map_tile(x * OVERVIEW + i, y * OVERVIEW + j) % TILE_TYPES]++;
            }
            int best = 0;
            for(int t = 1; t < TILE_TYPES; t++) {
                if(count[t] > count[best]) best = t;
            }
            if(count[T_ROAD] >= 3) best = T_ROAD;
            else if(count[T_STREET] >= 4 && best != T_WATER) best = T_STREET;
            overview[y][x] = PAPER[best];
        }
    }
    overview_ready = true;
}

static const float ZOOM_TILES[5] = {8, 4, 2, 1, 0.5f}; // tiles per HUD pixel

// A map point to layout coordinates on the city map.
static void map_xy(float wx, float wy, float* lx, float* ly) {
    float z = ZOOM_TILES[G.map_zoom];
    *lx = (UW / 2 + (wx - G.map_x) / TILE / z) / UI_S;
    *ly = (UH / 2 + (wy - G.map_y) / TILE / z) / UI_S;
}

static void render_map(void) {
    if(!overview_ready) make_overview();
    float z = ZOOM_TILES[G.map_zoom];
    float cx = G.map_x / TILE, cy = G.map_y / TILE;
    for(int y = 0; y < UH; y++) {
        float ty = cy + (y - UH / 2) * z;
        for(int x = 0; x < UW; x++) {
            float tx = cx + (x - UW / 2) * z;
            uint32_t c;
            if(tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) {
                c = PAPER[T_WATER];
            } else if(z >= OVERVIEW) {
                c = overview[(int)ty / OVERVIEW][(int)tx / OVERVIEW];
            } else if(z >= 2) {
                // 2x2 tiles per pixel: roads first.
                int ix = (int)tx, iy = (int)ty, best = map_tile(ix, iy);
                for(int k = 1; k < 4; k++) {
                    int t = map_tile(ix + (k & 1), iy + (k >> 1));
                    if(t == T_ROAD || (t == T_STREET && best != T_ROAD)) best = t;
                }
                c = PAPER[best % TILE_TYPES];
            } else {
                c = PAPER[map_tile((int)tx, (int)ty) % TILE_TYPES];
                // Building edges at street level, so blocks show their courtyards.
                if(z <= 1 && map_tile((int)tx, (int)ty) == T_BUILDING && map_tile((int)tx, (int)(ty - z)) != T_BUILDING) c = shade(c, 170);
            }
            fb[y][x] = c;
        }
    }
    // The route.
    int from;
    const int16_t *px, *py;
    int n = nav_path(&from, &px, &py);
    uint32_t rc = route_colour();
    int step = G.map_zoom <= 1 ? 4 : G.map_zoom == 2 ? 2 : 1;
    for(int i = from; i + step < n; i += step) {
        float ax, ay, bx, by;
        map_xy(nav_cell_x(px[i]), nav_cell_x(py[i]), &ax, &ay);
        map_xy(nav_cell_x(px[i + step]), nav_cell_x(py[i + step]), &bx, &by);
        if((ax < -10 && bx < -10) || (ax > SW + 10 && bx > SW + 10) || (ay < -10 && by < -10) || (ay > SH + 10 && by > SH + 10)) continue;
        float dx = bx - ax, dy = by - ay;
        fill_rotated((ax + bx) / 2, (ay + by) / 2, m_sqrt(dx * dx + dy * dy) + 1.5f, 2.6f, m_atan2(dy, dx), rc, 240);
    }
    int k;
    float wx, wy, lx, ly;
    if(nav_active(&k, &wx, &wy)) {
        map_xy(wx, wy, &lx, &ly);
        fill_rect((int)lx - 1, (int)ly - 14, 2, 14, C_DARK);
        V2 flag[3] = {{lx + 1, ly - 14}, {lx + 11, ly - 10}, {lx + 1, ly - 6}};
        fill_poly(flag, 3, rc, 256);
    }
    // Names: districts when zoomed out, landmarks closer in.
    if(G.map_zoom >= 1 && G.map_zoom <= 2) {
        for(int i = 0; i < GTF_DISTRICT_COUNT; i++) {
            map_xy(PTX(gtf_districts[i]) * TILE, PTY(gtf_districts[i]) * TILE, &lx, &ly);
            if(lx < -60 || ly < -10 || lx > SW + 60 || ly > SH + 10) continue;
            text_center(&font_small, (int)lx, (int)ly - 6, gtf_districts[i].name, RGB(70, 60, 80));
        }
    }
    for(int i = 0; i < GTF_LANDMARK_COUNT; i++) {
        map_xy(PTX(gtf_landmarks[i]) * TILE, PTY(gtf_landmarks[i]) * TILE, &lx, &ly);
        if(lx < -60 || ly < -10 || lx > SW + 60 || ly > SH + 10) continue;
        fill_circle(lx, ly, 2.5f, C_PINK, 256);
        if(G.map_zoom >= 4 || i == G.map_pick) text_shadow(&font_small, (int)lx + 5, (int)ly - 6, gtf_landmarks[i].name, C_PINK);
    }
    // You, and the mission objective.
    if(G.mode == MODE_STORY && G.has_target) {
        map_xy(G.tx, G.ty, &lx, &ly);
        fill_circle(lx, ly, 5, C_DARK, 256);
        fill_circle(lx, ly, 4, C_GOLD, 256);
    }
    // You: a big arrow pointing the way you're heading, with a pulsing ring so it's easy to find.
    // Scrolled away from yourself? An arrow at the edge points back to you.
    map_xy(G.p.x, G.p.y, &lx, &ly);
    float pa = player_heading();
    if(lx > 10 && ly > 26 && lx < SW - 10 && ly < SH - 26) {
        float pulse = m_sin(G.time * 4) * 0.5f + 0.5f;
        fill_circle(lx, ly, 15 + pulse * 6, RGB(80, 170, 255), (int)(150 - pulse * 120));
        fill_circle(lx, ly, 14, RGB(12, 12, 16), 200);
        nav_arrow(lx, ly, pa, 11, C_WHITE);
        // Dots ahead: the way you're going.
        for(int i = 1; i <= 3; i++) {
            float dx = lx + m_cos(pa) * (16 + i * 7), dy = ly + m_sin(pa) * (16 + i * 7);
            fill_circle(dx, dy, 2.6f, RGB(12, 12, 16), 200);
            fill_circle(dx, dy, 1.8f, C_WHITE, 256 - i * 50);
        }
    } else {
        float dx = lx - SW / 2.0f, dy = ly - SH / 2.0f, a = m_atan2(dy, dx);
        float kx = dx ? (SW / 2.0f - 18) / m_abs(dx) : 1e9f, ky = dy ? (SH / 2.0f - 34) / m_abs(dy) : 1e9f;
        float k = kx < ky ? kx : ky;
        float ex = SW / 2.0f + dx * k, ey = SH / 2.0f + dy * k;
        fill_circle(ex, ey, 11, RGB(12, 12, 16), 200);
        nav_arrow(ex, ey, a, 8, C_WHITE);
        text_center(&font_small, (int)ex, (int)ey + (ey < SH / 2 ? 12 : -24), "You", C_WHITE);
    }
    // The cursor, with the street and district under it.
    float ccx = SW / 2.0f, ccy = SH / 2.0f;
    fill_rect((int)ccx - 9, (int)ccy, 6, 1, C_DARK);
    fill_rect((int)ccx + 4, (int)ccy, 6, 1, C_DARK);
    fill_rect((int)ccx, (int)ccy - 9, 1, 6, C_DARK);
    fill_rect((int)ccx, (int)ccy + 4, 1, 6, C_DARK);
    panel(0, 0, SW, 18);
    text_shadow(&font_bold, 8, 2, "BERLIN", C_PINK);
    text_shadow(&font_small, 64, 3, "Arrows move   Space/Shift zoom   Enter GPS   Q places   R mission GPS   M back", C_WHITE);
    char buf[96] = "";
    const char* street = "";
    int ctx = (int)(G.map_x / TILE), cty = (int)(G.map_y / TILE);
    for(int r = 0; r <= 2 && !street[0]; r++) {
        for(int k2 = 0; k2 < 9 && !street[0]; k2++) street = street_name(ctx + (k2 % 3 - 1) * r, cty + (k2 / 3 - 1) * r);
    }
    char* e = str_cat(buf, street[0] ? street : "");
    if(street[0]) e = str_cat(e, ", ");
    str_cat(e, district_at(G.map_x, G.map_y));
    panel(0, SH - 18, SW, 18);
    text_shadow(&font_bold, 8, SH - 16, buf, C_WHITE);
    float metres, total;
    const char* onto;
    if(nav_next(&metres, &onto, &total) != NAV_NONE) {
        char d[32];
        long m = (long)total;
        e = fmt_int(d, m / 1000);
        *e++ = '.';
        *e++ = (char)('0' + (m % 1000) / 100);
        *e = 0;
        str_cat(e, " km to go");
        text_shadow(&font_bold, SW - 8 - text_width(&font_bold, d), SH - 16, d, rc);
    }
    if(G.msg_time > 0) text_center(&font_bold, SW / 2, SH - 40, G.msg, C_DARK);
}

// --- Menus and screens --------------------------------------------------------------------------------------

static void logo(int cy) {
    // "GTF" in huge letters with a hard shadow, then the subtitle.
    const char* big = "GTF";
    int k = 3, w = text_width(&font_big, big) * k;
    int x = SW / 2 - w / 2;
    text_scaled(&font_big, x + 4, cy + 4, big, C_DARK, k);
    text_scaled(&font_big, x, cy, big, C_PINK, k);
    text_scaled(&font_big, x, cy, big, C_PINK, k);
    const char* sub = "GRAND THEFT FLIPPER";
    text_outline(&font_bold, SW / 2 - text_width(&font_bold, sub) / 2, cy + 64, sub, C_WHITE, C_DARK);
    const char* city = "B E R L I N";
    text_outline(&font_big, SW / 2 - text_width(&font_big, city) / 2, cy + 80, city, C_GOLD, C_DARK);
}

static void vignette(int alpha) {
    for(int y = 0; y < SH; y++) {
        int d = y < SH / 2 ? SH / 2 - y : y - SH / 2;
        blend_rect(0, y, SW, 1, C_DARK, alpha / 2 + alpha * d / SH);
    }
}

static void menu_list(const char* const* items, int n, int y, int sel) {
    for(int i = 0; i < n; i++) {
        bool on = i == sel;
        int w = text_width(&font_bold, items[i]);
        if(on) {
            blend_rect(SW / 2 - w / 2 - 12, y + i * 20 - 3, w + 24, 18, C_PINK, 200);
        }
        text_shadow(&font_bold, SW / 2 - w / 2, y + i * 20, items[i], on ? C_WHITE : C_GREY);
    }
}

const char* const* menu_items(int* n); // game.c
const char* const* pause_items(int* n);

static void big_banner(const char* s, uint32_t c, int alpha) {
    blend_rect(0, SH / 2 - 30, SW, 60, C_DARK, alpha * 3 / 4);
    int k = 2, w = text_width(&font_big, s) * k;
    text_scaled(&font_big, SW / 2 - w / 2 + 3, SH / 2 - 22 + 3, s, C_DARK, k);
    text_scaled(&font_big, SW / 2 - w / 2, SH / 2 - 22, s, c, k);
}

static void controls_screen(void) {
    blend_rect(0, 0, SW, SH, C_DARK, 225);
    text_center(&font_big, SW / 2, 14, "CONTROLS", C_PINK);
    static const char* const ROWS[][2] = {
        {"W / Up", "Walk or accelerate"},
        {"S / Down", "Step back, or brake and reverse"},
        {"A D / Left Right / mouse", "Turn and steer (click in for the mouse)"},
        {"Shift / right button", "Sprint, or handbrake to drift"},
        {"Space / left button", "Shoot or punch: aims for you"},
        {"E / F / Enter", "Get in or out of a vehicle"},
        {"Q / Tab", "Next weapon"},
        {"R", "Next radio station (in a vehicle)"},
        {"M      Esc / P", "City map      Pause"},
        {"Green ring + gun out", "Rob a Spaeti till"},
        {"Pink ring, cops after you", "Respray: lose them for $100"},
        {"Star pickups", "Bribes: one star less"},
    };

    for(int i = 0; i < (int)(sizeof(ROWS) / sizeof(ROWS[0])); i++) {
        text_shadow(&font_bold, 60, 48 + i * 16, ROWS[i][0], C_GOLD);
        text_shadow(&font_small, 250, 49 + i * 16, ROWS[i][1], C_WHITE);
    }
    text_center(&font_small, SW / 2, SH - 18, "Enter / Esc: back", C_GREY);
}

static void briefing_screen(void) {
    blend_rect(0, 0, SW, SH, C_DARK, 200);
    char buf[64];
    buf[0] = 0;
    char* e = str_cat(buf, "Mission ");
    e = fmt_int(e, G.mission + 1);
    blend_rect(0, 30, SW, 34, C_PINK, 200);
    text_shadow(&font_small, 40, 34, buf, C_WHITE);
    text_shadow(&font_big, 40, 42, G.m.title, C_WHITE);
    int pages;
    const char* txt = briefing_page(G.mission, G.page, &pages);
    text_wrap(&font_bold, 40, 84, SW - 80, txt, C_WHITE);
    // Page dots.
    for(int i = 0; i < pages; i++) fill_circle(SW / 2 - (pages - 1) * 6 + i * 12, SH - 40, 3, i == G.page ? C_PINK : C_GREY, 256);
    text_center(&font_small, SW / 2, SH - 26, G.page + 1 < pages ? "Enter: next page    Esc: back" : "Enter: start mission    Esc: back", C_GREY);
}

void render_screen(void) {
    char buf[96];
    int n;
    switch(G.state) {
    case S_TITLE: {
        vignette(150);
        logo(40);
        if((int)(G.state_time * 2) & 1 || G.state_time < 1) text_center(&font_bold, SW / 2, SH - 50, "Press Enter", C_WHITE);
        text_center(&font_small, SW / 2, SH - 18, "Map data (c) OpenStreetMap contributors", C_GREY);
        break;
    }
    case S_MENU: {
        vignette(170);
        logo(14);
        const char* const* items = menu_items(&n);
        menu_list(items, n, 136, G.sel);
        if(G.sel == 1) text_center(&font_small, SW / 2, SH - 18, "Left / Right: choose a mission you've reached", C_GREY);
        else text_center(&font_small, SW / 2, SH - 18, "Arrows: choose    Enter: go", C_GREY);
        break;
    }
    case S_PAUSE: {
        blend_rect(0, 0, SW, SH, C_DARK, 170);
        text_center(&font_big, SW / 2, 40, "PAUSED", C_PINK);
        if(G.mode == MODE_STORY) {
            buf[0] = 0;
            char* e = str_cat(buf, "Mission ");
            e = fmt_int(e, G.mission + 1);
            str_cat(str_cat(e, ": "), G.m.title);
            text_center(&font_small, SW / 2, 70, buf, C_GREY);
        }
        const char* const* items = pause_items(&n);
        menu_list(items, n, 100, G.sel);
        // Stats.
        buf[0] = 0;
        char* e = str_cat(buf, "Cars stolen ");
        e = fmt_int(e, G.cars_stolen);
        e = str_cat(e, "    People killed ");
        e = fmt_int(e, G.peds_killed);
        e = str_cat(e, "    Tills robbed ");
        fmt_int(e, G.robbed);
        text_center(&font_small, SW / 2, 186, buf, C_GREY);
        break;
    }
    case S_MAP:
        render_map();
        break;
    case S_CONTROLS:
        controls_screen();
        break;
    case S_BRIEF:
        briefing_screen();
        break;
    case S_PASSED: {
        big_banner("MISSION PASSED", C_GOLD, 256);
        buf[0] = 0;
        char* e = str_cat(buf, "+");
        fmt_money(e, G.m.reward);
        text_center(&font_big, SW / 2, SH / 2 + 36, buf, C_MONEY);
        if(G.state_time > 1) text_center(&font_small, SW / 2, SH - 24, "Enter: next mission    Esc: menu", C_WHITE);
        break;
    }
    case S_FAILED:
        big_banner("MISSION FAILED", C_RED, 256);
        text_center(&font_bold, SW / 2, SH / 2 + 36, G.fail_reason, C_WHITE);
        if(G.state_time > 1) text_center(&font_small, SW / 2, SH - 24, "Enter: try again    Esc: menu", C_WHITE);
        break;
    case S_WASTED: {
        int a = (int)(G.state_time * 200);
        blend_rect(0, 0, SW, SH, RGB(120, 0, 0), a > 120 ? 120 : a);
        big_banner("WASTED", C_RED, a > 256 ? 256 : a);
        break;
    }
    case S_BUSTED: {
        int a = (int)(G.state_time * 200);
        blend_rect(0, 0, SW, SH, RGB(0, 20, 110), a > 120 ? 120 : a);
        big_banner("BUSTED", C_BLUE, a > 256 ? 256 : a);
        break;
    }
    case S_END:
        blend_rect(0, 0, SW, SH, C_DARK, 200);
        logo(20);
        text_center(&font_bold, SW / 2, 140, "You did it. Berlin is yours.", C_WHITE);
        fmt_money(buf, G.p.money);
        text_center(&font_big, SW / 2, 162, buf, C_MONEY);
        text_center(&font_small, SW / 2, 200, "Thanks for playing GTF Berlin.", C_GREY);
        text_center(&font_small, SW / 2, SH - 20, "Enter: back to the menu", C_GREY);
        break;
    default:
        break;
    }
}
