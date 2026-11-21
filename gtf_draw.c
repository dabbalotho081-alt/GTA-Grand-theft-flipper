#include "gtf.h"
#include "gtf_map.h"
#include "gtf_sprites.h"
#include "gtf_story.h"
#include "gtf_music.h"
#include "gtf_shops.h"
#include "gtf_property.h"
#include "gtf_jobs.h"
#include "gtf_extras.h"
#include "gtf_loading.h"
#include "gtf_rampage.h"
#include "gtf_awards.h"
#include "gtf_ubahn.h"
#include "gtf_bribe.h"

_Static_assert(GTF_SPRITE_CAR_TYPES == GTF_CAR_TYPES, "regenerate sprites");

#define VIS_W (SCREEN_W / TILE_SIZE + 3)
#define VIS_H (SCREEN_H / TILE_SIZE + 3)

static TileType vis[VIS_H][VIS_W];
static int vis_tx0, vis_ty0;

static uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static TileType tile(int tx, int ty) {
    int x = tx - vis_tx0, y = ty - vis_ty0;
    if(x >= 0 && y >= 0 && x < VIS_W && y < VIS_H) return vis[y][x];
    return gtf_get_tile(tx, ty);
}

static void draw_sprite(Canvas* canvas, const GTFSprite* s, int cx, int cy) {
    int x = cx - s->w / 2, y = cy - s->h / 2;
    canvas_set_bitmap_mode(canvas, true);
    if(s->shadow) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_xbm(canvas, x + 2, y + 2, s->w, s->h, s->shadow);
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_xbm(canvas, x, y, s->w, s->h, s->mask);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_xbm(canvas, x, y, s->w, s->h, s->ink);
}

// Vehicles are stored facing up; this turns one to face `dir` and adds its shadow
// (the mask on a checkerboard). The result lives until the next call.
const GTFSprite* gtf_car_sprite(uint8_t type, Direction dir) {
    static uint8_t mask[GTF_CAR_SPRITE_MAX_BYTES], ink[GTF_CAR_SPRITE_MAX_BYTES], shadow[GTF_CAR_SPRITE_MAX_BYTES];
    static GTFSprite out = {0, 0, mask, ink, shadow};
    const GTFSprite* up = &spr_car_up[type];
    int w = up->w, h = up->h, src_row = (w + 7) / 8;
    bool turned = dir == DirLeft || dir == DirRight;
    int nw = turned ? h : w, nh = turned ? w : h, row = (nw + 7) / 8;
    memset(mask, 0, sizeof(mask));
    memset(ink, 0, sizeof(ink));
    memset(shadow, 0, sizeof(shadow));
    for(int y = 0; y < nh; y++) {
        for(int x = 0; x < nw; x++) {
            int sx = x, sy = y;
            if(dir == DirDown) {
                sx = w - 1 - x;
                sy = h - 1 - y;
            } else if(dir == DirRight) {
                sx = y;
                sy = h - 1 - x;
            } else if(dir == DirLeft) {
                sx = w - 1 - y;
                sy = x;
            }
            int si = sy * src_row + sx / 8, sb = 1 << (sx % 8);
            int di = y * row + x / 8, db = 1 << (x % 8);
            if(up->mask[si] & sb) {
                mask[di] |= db;
                if((x + y) % 2 == 0) shadow[di] |= db;
            }
            if(up->ink[si] & sb) ink[di] |= db;
        }
    }
    out.w = (uint8_t)nw;
    out.h = (uint8_t)nh;
    return &out;
}

static const uint8_t SKULL[] = {0x3e, 0x7f, 0x49, 0x49, 0x7f, 0x36, 0x2a}; // 7x7

static bool on_screen(int sx, int sy, int margin) {
    return sx > -margin && sx < SCREEN_W + margin && sy > -margin && sy < SCREEN_H + margin;
}

// Draws text with '\n' line breaks; returns the y below the last line.
static int draw_lines(Canvas* canvas, int x, int y, const char* text, int line_h) {
    char line[40];
    while(*text) {
        size_t n = strcspn(text, "\n");
        if(n >= sizeof(line)) n = sizeof(line) - 1;
        memcpy(line, text, n);
        line[n] = '\0';
        canvas_draw_str(canvas, x, y, line);
        y += line_h;
        text += n;
        if(*text == '\n') text++;
    }
    return y;
}

// Solid arrow whose tip is at (x, y), pointing in dir.
static void draw_arrow(Canvas* canvas, int x, int y, Direction dir, int size) {
    for(int i = 0; i <= size; i++) {
        switch(dir) {
        case DirUp:
            canvas_draw_line(canvas, x - i, y + i, x + i, y + i);
            break;
        case DirDown:
            canvas_draw_line(canvas, x - i, y - i, x + i, y - i);
            break;
        case DirLeft:
            canvas_draw_line(canvas, x + i, y - i, x + i, y + i);
            break;
        case DirRight:
            canvas_draw_line(canvas, x - i, y - i, x - i, y + i);
            break;
        }
    }
}

static void draw_outlined_arrow(Canvas* canvas, int x, int y, Direction dir, int size) {
    canvas_set_color(canvas, ColorWhite);
    static const int8_t ox[] = {0, 0, -1, 1};
    static const int8_t oy[] = {-1, 1, 0, 0};
    for(int d = 0; d < 4; d++) draw_arrow(canvas, x + ox[d], y + oy[d], dir, size + 1);
    canvas_set_color(canvas, ColorBlack);
    draw_arrow(canvas, x, y, dir, size);
}

static bool is_lane(TileType t) {
    return t == TileRoad || t == TileStreet;
}

static bool is_open(TileType t) {
    // Curbs are drawn toward buildings and water, not toward other open ground.
    return t != TileBuilding && t != TileWater;
}

static void curbs(Canvas* canvas, int sx, int sy, int tx, int ty, bool (*same)(TileType)) {
    if(!same(tile(tx, ty - 1))) canvas_draw_line(canvas, sx, sy, sx + 7, sy);
    if(!same(tile(tx, ty + 1))) canvas_draw_line(canvas, sx, sy + 7, sx + 7, sy + 7);
    if(!same(tile(tx - 1, ty))) canvas_draw_line(canvas, sx, sy, sx, sy + 7);
    if(!same(tile(tx + 1, ty))) canvas_draw_line(canvas, sx + 7, sy, sx + 7, sy + 7);
}

static bool is_runway(TileType t) {
    return t == TileRunway;
}

static void draw_ground(Canvas* canvas, int sx, int sy, int tx, int ty, TileType type, uint32_t tick) {
    canvas_set_color(canvas, ColorBlack);
    switch(type) {
    case TileRoad: {
        curbs(canvas, sx, sy, tx, ty, is_open);
        bool horiz = is_lane(tile(tx - 1, ty)) && is_lane(tile(tx + 1, ty));
        bool vert = is_lane(tile(tx, ty - 1)) && is_lane(tile(tx, ty + 1));
        // The center line sits on the edge shared by the two lanes of a main road.
        if(horiz && !vert && tx % 2 == 0 && tile(tx, ty + 1) == TileRoad) {
            canvas_draw_line(canvas, sx + 1, sy + 7, sx + 4, sy + 7);
        } else if(vert && !horiz && ty % 2 == 0 && tile(tx + 1, ty) == TileRoad) {
            canvas_draw_line(canvas, sx + 7, sy + 1, sx + 7, sy + 4);
        } else if(horiz && vert && !is_lane(tile(tx - 1, ty - 1))) {
            // Zebra crossing at the corner of a junction.
            for(int i = 1; i < 8; i += 2) canvas_draw_line(canvas, sx + i, sy + 1, sx + i, sy + 3);
        }
        break;
    }
    case TileStreet:
        curbs(canvas, sx, sy, tx, ty, is_open);
        break;
    case TileFoot:
        canvas_draw_dot(canvas, sx + 1, sy + 1);
        canvas_draw_dot(canvas, sx + 5, sy + 1);
        canvas_draw_dot(canvas, sx + 3, sy + 5);
        canvas_draw_dot(canvas, sx + 7, sy + 5);
        break;
    case TilePark: {
        uint32_t h = hash2(tx, ty);
        int gx = sx + (int)(h % 5) + 1, gy = sy + (int)((h >> 4) % 5) + 2;
        canvas_draw_dot(canvas, gx, gy);
        canvas_draw_dot(canvas, gx + 1, gy - 1);
        canvas_draw_dot(canvas, gx + 2, gy);
        break;
    }
    case TileWater: {
        canvas_draw_box(canvas, sx, sy, TILE_SIZE, TILE_SIZE);
        canvas_set_color(canvas, ColorWhite);
        int phase = (int)((tick / 6 + (uint32_t)(tx * 3 + ty * 5)) % 8);
        int wy = sy + 2 + ((tx + ty) % 2) * 3;
        int wx = sx + phase - 1;
        canvas_draw_dot(canvas, wx, wy);
        canvas_draw_dot(canvas, wx + 1, wy - 1);
        canvas_draw_dot(canvas, wx + 2, wy);
        canvas_set_color(canvas, ColorBlack);
        break;
    }
    case TileRunway:
        curbs(canvas, sx, sy, tx, ty, is_runway);
        if((tx + ty) % 3 == 0) canvas_draw_box(canvas, sx + 3, sy + 3, 3, 2);
        break;
    case TileApron:
        canvas_draw_dot(canvas, sx + 1, sy + 2);
        canvas_draw_dot(canvas, sx + 5, sy + 2);
        canvas_draw_dot(canvas, sx + 3, sy + 6);
        canvas_draw_dot(canvas, sx + 7, sy + 6);
        break;
    case TileBuilding:
        break;
    }
}

static void draw_trees(Canvas* canvas, int cam_x, int cam_y) {
    for(int y = 0; y < VIS_H; y++) {
        for(int x = 0; x < VIS_W; x++) {
            if(vis[y][x] != TilePark) continue;
            int tx = vis_tx0 + x, ty = vis_ty0 + y;
            uint32_t h = hash2(tx * 7, ty * 13);
            int sx = tx * TILE_SIZE + 4 - cam_x + (int)(h % 3) - 1;
            int sy = ty * TILE_SIZE + 4 - cam_y + (int)((h >> 3) % 3) - 1;
            if(h % 4 == 0) {
                draw_sprite(canvas, &spr_tree, sx, sy);
            } else if(h % 4 == 1) {
                draw_sprite(canvas, &spr_bush, sx, sy);
            }
        }
    }
}

// GTA 2-style buildings: roofs are projected away from the screen center by their height.
static const int HEIGHTS[] = {0, 3, 5, 7};

static int level_of(int tx, int ty) {
    return 1 + (int)(hash2(tx >> 2, ty >> 2) % 3);
}

static int proj_x(int px, int h) {
    return px + (((px - SCREEN_W / 2) * h) >> 6);
}

static int proj_y(int py, int h) {
    return py + (((py - SCREEN_H / 2) * h) >> 6);
}

static int neighbor_level(int tx, int ty) {
    return tile(tx, ty) == TileBuilding ? level_of(tx, ty) : 0;
}

// Fills the shape a rectangle sweeps through as it slides (and grows) from A to B: one span per
// row, instead of a stack of overlapping boxes. Rectangles are half-open: [x0, x1) x [y0, y1).
static void fill_sweep(Canvas* canvas, int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1) {
    int ymin = ay0 < by0 ? ay0 : by0, ymax = (ay1 > by1 ? ay1 : by1) - 1;
    if(ymin < 0) ymin = 0;
    if(ymax > SCREEN_H - 1) ymax = SCREEN_H - 1;
    for(int y = ymin; y <= ymax; y++) {
        // The part t of the slide (0 = A, 1 = B) at which the rectangle covers this row.
        float lo = 0.0f, hi = 1.0f;
        float a = (float)ay0, d = (float)(by0 - ay0); // top edge must be at or above y
        if(d > 0) {
            float t = ((float)y - a) / d;
            if(t < hi) hi = t;
        } else if(d < 0) {
            float t = ((float)y - a) / d;
            if(t > lo) lo = t;
        } else if(a > (float)y) {
            continue;
        }
        a = (float)(ay1 - 1), d = (float)(by1 - ay1); // bottom edge must be at or below y
        if(d > 0) {
            float t = ((float)y - a) / d;
            if(t > lo) lo = t;
        } else if(d < 0) {
            float t = ((float)y - a) / d;
            if(t < hi) hi = t;
        } else if(a < (float)y) {
            continue;
        }
        if(lo > hi) continue;
        float l0 = (float)ax0 + (float)(bx0 - ax0) * lo, l1 = (float)ax0 + (float)(bx0 - ax0) * hi;
        float r0 = (float)ax1 + (float)(bx1 - ax1) * lo, r1 = (float)ax1 + (float)(bx1 - ax1) * hi;
        int x0 = (int)((l0 < l1 ? l0 : l1) + 0.5f), x1 = (int)((r0 > r1 ? r0 : r1) + 0.5f);
        if(x0 < 0) x0 = 0;
        if(x1 > SCREEN_W) x1 = SCREEN_W;
        if(x1 > x0) canvas_draw_box(canvas, x0, y, x1 - x0, 1);
    }
}

static void draw_building_level(Canvas* canvas, int cam_x, int cam_y, int level) {
    int h = HEIGHTS[level];

    for(int pass = 0; pass < 2; pass++) {
        for(int y = 0; y < VIS_H; y++) {
            for(int x = 0; x < VIS_W; x++) {
                if(vis[y][x] != TileBuilding) continue;
                int tx = vis_tx0 + x, ty = vis_ty0 + y;
                if(level_of(tx, ty) != level) continue;

                int sx = tx * TILE_SIZE - cam_x, sy = ty * TILE_SIZE - cam_y;
                int rx0 = proj_x(sx, h), ry0 = proj_y(sy, h);
                int rx1 = proj_x(sx + TILE_SIZE, h), ry1 = proj_y(sy + TILE_SIZE, h);
                int up = neighbor_level(tx, ty - 1), down = neighbor_level(tx, ty + 1);
                int left = neighbor_level(tx - 1, ty), right = neighbor_level(tx + 1, ty);

                if(pass == 0) {
                    if(up >= level && down >= level && left >= level && right >= level) continue;
                    // Walls: everything the footprint sweeps through on its way up to the roof.
                    canvas_set_color(canvas, ColorBlack);
                    fill_sweep(canvas, sx, sy, sx + TILE_SIZE, sy + TILE_SIZE, rx0, ry0, rx1, ry1);
                    continue;
                }

                canvas_set_color(canvas, ColorWhite);
                canvas_draw_box(canvas, rx0, ry0, rx1 - rx0, ry1 - ry0);
                canvas_set_color(canvas, ColorBlack);
                if(up != level) canvas_draw_line(canvas, rx0, ry0, rx1 - 1, ry0);
                if(down != level) canvas_draw_line(canvas, rx0, ry1 - 1, rx1 - 1, ry1 - 1);
                if(left != level) canvas_draw_line(canvas, rx0, ry0, rx0, ry1 - 1);
                if(right != level) canvas_draw_line(canvas, rx1 - 1, ry0, rx1 - 1, ry1 - 1);

                // Hatched roof surface, leaving a clear parapet strip along the edges.
                int hx0 = rx0 + (left != level ? 3 : 0), hx1 = rx1 - 1 - (right != level ? 3 : 0);
                int hy0 = ry0 + (up != level ? 3 : 0), hy1 = ry1 - 1 - (down != level ? 3 : 0);
                int anchor = cam_x + cam_y;
                int cmin = hx0 + hy0, cmax = hx1 + hy1;
                for(int c = cmin + (((-(cmin + anchor)) % 4) + 4) % 4; c <= cmax; c += 4) {
                    int xa = hx0 > c - hy1 ? hx0 : c - hy1;
                    int xb = hx1 < c - hy0 ? hx1 : c - hy0;
                    if(xa <= xb) canvas_draw_line(canvas, xa, c - xa, xb, c - xb);
                }

                uint32_t d = hash2(tx * 31, ty * 17) % 12;
                int cx = (rx0 + rx1) / 2, cy = (ry0 + ry1) / 2;
                if(d < 4) {
                    canvas_set_color(canvas, ColorWhite);
                    canvas_draw_box(canvas, cx - 3, cy - 3, 6, 6);
                    canvas_set_color(canvas, ColorBlack);
                }
                if(d == 0) {
                    canvas_draw_box(canvas, cx - 1, cy - 1, 2, 2);
                } else if(d == 1) {
                    canvas_draw_frame(canvas, cx - 2, cy - 2, 4, 4);
                } else if(d == 2) {
                    canvas_draw_frame(canvas, cx - 2, cy - 1, 4, 3);
                    canvas_draw_dot(canvas, cx, cy);
                } else if(d == 3) {
                    canvas_draw_circle(canvas, cx, cy, 1);
                }
            }
        }
    }
}

static void draw_particles(Canvas* canvas, GTFGame* game, int cam_x, int cam_y, bool ground) {
    for(int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &game->particles[i];
        if(p->ttl == 0) continue;
        bool on_ground = p->type == ParticleSplat || p->type == ParticleScorch || p->type == ParticleWake;
        if(on_ground != ground) continue;
        int sx = (int)p->x - cam_x, sy = (int)p->y - cam_y;
        if(!on_screen(sx, sy, 8)) continue;
        switch(p->type) {
        case ParticleSplat:
            draw_sprite(canvas, &spr_splat, sx, sy);
            break;
        case ParticleFlash:
            draw_sprite(canvas, &spr_flash, sx, sy);
            break;
        case ParticleSpark:
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_dot(canvas, sx, sy);
            canvas_draw_dot(canvas, sx + 1, sy + 1);
            break;
        case ParticleSmoke:
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_circle(canvas, sx, sy, 1 + (10 - p->ttl) / 4);
            break;
        case ParticleFire:
            draw_sprite(canvas, (p->ttl + i) % 2 ? &spr_flame0 : &spr_flame1, sx, sy);
            break;
        case ParticleScorch:
            // A dithered burn mark on the ground.
            canvas_set_color(canvas, ColorBlack);
            for(int dy = -3; dy <= 3; dy++) {
                for(int dx = -5; dx <= 5; dx++) {
                    if(dx * dx * 9 + dy * dy * 25 <= 225 && ((sx + dx + sy + dy) & 1)) canvas_draw_dot(canvas, sx + dx, sy + dy);
                }
            }
            break;
        case ParticleWake:
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_dot(canvas, sx, sy);
            if(p->ttl > 6) {
                canvas_draw_dot(canvas, sx - 1, sy + 1);
                canvas_draw_dot(canvas, sx + 1, sy + 1);
            }
            canvas_set_color(canvas, ColorBlack);
            break;
        case ParticleExplosion: {
            int r = 3 + (12 - p->ttl);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_disc(canvas, sx, sy, r + 1);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_circle(canvas, sx, sy, r);
            if(p->ttl > 5) canvas_draw_disc(canvas, sx, sy, r / 2);
            for(int k = 0; k < 4; k++) {
                int dx = (k & 1 ? 1 : -1) * (r + 2), dy = (k & 2 ? 1 : -1) * (r + 2);
                canvas_draw_dot(canvas, sx + dx, sy + dy);
            }
            break;
        }
        }
    }
}

static void header(Canvas* canvas, const char* title, const char* right);

// Awards: a tick for each one earned, progress for the rest.
static void draw_awards(Canvas* canvas, GTFGame* game) {
    char head[16], prog[32];
    snprintf(head, sizeof(head), "%d/%d", gtf_awards_earned(game), AWARD_COUNT);
    header(canvas, "Awards", head);
    canvas_set_font(canvas, FontSecondary);
    for(int r = 0; r < 5 && game->awards_scroll + r < AWARD_COUNT; r++) {
        int i = game->awards_scroll + r, y = 21 + r * 9;
        uint32_t have = gtf_award_progress(game, i), want = gtf_award_target(i);
        canvas_draw_str(canvas, 3, y, gtf_award_name(i));
        if(have >= want) {
            // A tick mark.
            canvas_draw_line(canvas, 110, y - 3, 112, y - 1);
            canvas_draw_line(canvas, 112, y - 1, 116, y - 5);
        } else {
            if(want >= 10000) {
                snprintf(prog, sizeof(prog), "%lu%%", (unsigned long)(have / (want / 100)));
            } else {
                snprintf(prog, sizeof(prog), "%lu/%lu", (unsigned long)have, (unsigned long)want);
            }
            canvas_draw_str_aligned(canvas, 120, y, AlignRight, AlignBottom, prog);
        }
    }
    if(game->awards_scroll > 0) draw_arrow(canvas, 124, 14, DirUp, 2);
    if(game->awards_scroll + 5 < AWARD_COUNT) draw_arrow(canvas, 124, 60, DirDown, 2);
}

// The U-Bahn: pick a station to ride to.
static void draw_ubahn(Canvas* canvas, GTFGame* game) {
    char fare[12];
    snprintf(fare, sizeof(fare), "$%d", UBAHN_FARE);
    header(canvas, gtf_ubahn_name(game->ubahn_from), fare);
    canvas_set_font(canvas, FontSecondary);
    int rows = UBAHN_COUNT - 1, first = game->ubahn_sel > 3 ? game->ubahn_sel - 3 : 0;
    if(first > rows - 4) first = rows - 4;
    for(int r = 0; r < 4 && first + r < rows; r++) {
        int row = first + r, y = 12 + r * 10;
        bool sel = row == game->ubahn_sel;
        if(sel) canvas_draw_rbox(canvas, 1, y, 120, 10, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        canvas_draw_str(canvas, 5, y + 8, gtf_ubahn_name(gtf_ubahn_destination(game, row)));
        canvas_set_color(canvas, ColorBlack);
    }
    if(first > 0) draw_arrow(canvas, 124, 14, DirUp, 2);
    if(first + 4 < rows) draw_arrow(canvas, 124, 50, DirDown, 2);
    canvas_draw_line(canvas, 0, 54, SCREEN_W - 1, 54);
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, game->ubahn_note ? game->ubahn_note : "OK: ride   Back: leave");
}

// The Controls page in the menu.
static void draw_controls_page(Canvas* canvas) {
    static const char* const ROWS[][2] = {
        {"Arrows", "walk and drive"},
        {"Tap arrow", "one step"},
        {"OK", "steal car, shoot"},
        {"Back", "weapon / radio"},
        {"Hold Back", "pause menu"},
        {"In menus", "Down works as OK"},
    };
    header(canvas, "Controls", NULL);
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < 6; i++) {
        canvas_draw_str(canvas, 2, 20 + i * 8, ROWS[i][0]);
        canvas_draw_str(canvas, 48, 20 + i * 8, ROWS[i][1]);
    }
}

// How to play, shown for a few seconds the first time play starts, until you move.
static void draw_controls(Canvas* canvas, GTFGame* game) {
    if(game->tick >= game->controls_until || game->player.in_car) return;
    static const char* const LINES[] = {"Arrows: walk, drive", "OK: steal car, shoot", "Back: switch weapon", "Hold Back: menu"};
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 7, 11, 114, 40, 3);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rframe(canvas, 8, 12, 112, 38, 2);
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < 4; i++) canvas_draw_str_aligned(canvas, 64, 14 + i * 9, AlignCenter, AlignTop, LINES[i]);
    canvas_set_color(canvas, ColorBlack);
}

// The station name, GTA-style, when you get in or change station.
static void draw_radio(Canvas* canvas, GTFGame* game) {
    const Player* p = &game->player;
    if(game->tick >= game->radio_banner || !p->in_car || p->car_index < 0) return;
    uint8_t radio = game->cars[p->car_index].radio;
    const char* name = "Radio off";
    const char* title = "";
    if(radio >= 1 && radio <= gtf_radio_count()) {
        const char* artist;
        name = gtf_radio_name(radio - 1);
        gtf_radio_now_playing(radio - 1, &artist, &title);
    }
    canvas_set_font(canvas, FontPrimary);
    int w = canvas_string_width(canvas, name);
    canvas_set_font(canvas, FontSecondary);
    int tw = canvas_string_width(canvas, title);
    if(tw > w) w = tw;
    w += 10;
    int h = title[0] ? 20 : 12;
    int x = (SCREEN_W - w) / 2;
    // Just under the top of the HUD, clear of the car in the middle; below the timer if one runs.
    int32_t timer = gtf_rampage_timer(game) ? (int32_t)gtf_rampage_timer(game) : game->mode == ModeStory ? game->story.timer : game->job.timer;
    int y = timer > 0 ? 22 : 11;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, x, y, w, h, 3);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rframe(canvas, x + 1, y + 1, w - 2, h - 2, 2);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, SCREEN_W / 2, y + 2, AlignCenter, AlignTop, name);
    if(title[0]) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, SCREEN_W / 2, y + 11, AlignCenter, AlignTop, title);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_hud(Canvas* canvas, GTFGame* game) {
    canvas_set_font(canvas, FontSecondary);

    // Health.
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 0, 0, 44, 9, 2);
    draw_sprite(canvas, &spr_heart, 5, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 0, 0, 44, 9, 2);
    canvas_draw_frame(canvas, 10, 2, 32, 5);
    if(game->player.health > 0) canvas_draw_box(canvas, 11, 3, (game->player.health * 30) / 100, 3);
    if(game->player.armor > 0) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 0, 8, 44, 9, 2);
        draw_sprite(canvas, &spr_armor, 5, 12);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 0, 8, 44, 9, 2);
        canvas_draw_frame(canvas, 10, 10, 32, 5);
        for(int x = 11; x < 11 + (game->player.armor * 30) / 100; x += 2) {
            canvas_draw_line(canvas, x, 11, x, 13);
        }
    }
    if(game->player.in_car) {
        const Car* car = &game->cars[game->player.car_index];
        int y = game->player.armor > 0 ? 16 : 8;
        bool danger = car->health < 40 && (game->tick / 4) % 2;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 0, y, 44, 9, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 0, y, 44, 9, 2);
        // Little car icon.
        canvas_draw_box(canvas, 2, y + 3, 6, 3);
        canvas_draw_line(canvas, 3, y + 2, 6, y + 2);
        canvas_draw_frame(canvas, 10, y + 2, 32, 5);
        if(!danger && car->health > 0) canvas_draw_box(canvas, 11, y + 3, (car->health * 30) / 100, 3);

        // Speedometer, under the money (same scale as the dealer's top speeds). It steps aside
        // for the few seconds the radio station's name is up.
        char kmh[20];
        int speed = (int)(fabsf(game->player.car_speed) * 45.0f + 0.5f);
        snprintf(kmh, sizeof(kmh), "%d km/h", speed > 999 ? 999 : speed);
        int kw = canvas_string_width(canvas, kmh) + 6;
        if(game->tick >= game->radio_banner) {
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_rbox(canvas, SCREEN_W - kw, 10, kw, 9, 2);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rframe(canvas, SCREEN_W - kw, 10, kw, 9, 2);
            canvas_draw_str_aligned(canvas, SCREEN_W - 3, 17, AlignRight, AlignBottom, kmh);
        }
    }

    // Wanted stars; they flash while the chase is on.
    int stars = game->player.wanted_level;
    if(stars > 0) {
        int w = stars * 9 + 3;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 46, 0, w, 10, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 46, 0, w, 10, 2);
        if((game->tick / 5) % 3) {
            for(int i = 0; i < stars; i++) draw_sprite(canvas, &spr_star, 52 + i * 9, 5);
        }
    }

    char money[16];
    gtf_format_money(money, sizeof(money), (uint32_t)(game->player.money > 0 ? game->player.money : 0));
    int mw = canvas_string_width(canvas, money) + 6;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 128 - mw, 0, mw, 10, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 128 - mw, 0, mw, 10, 2);
    canvas_draw_str(canvas, 131 - mw, 8, money);
    if(game->weather != WeatherClear) {
        draw_sprite(canvas, game->weather == WeatherSnow ? &spr_icon_snow : &spr_icon_rain, 124 - mw, 5);
    }

    if(gtf_armed(&game->player)) {
        static const GTFSprite* const ICONS[WEAPON_COUNT] = {
            NULL, &spr_gun, &spr_smg, &spr_shotgun, &spr_rocket};
        const GTFSprite* icon = ICONS[game->player.weapon];
        char ammo[8];
        snprintf(ammo, sizeof(ammo), "%d", game->player.ammo[game->player.weapon]);
        int w = icon->w + canvas_string_width(canvas, ammo) + 5;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 0, 54, w, 10, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 0, 54, w, 10, 2);
        draw_sprite(canvas, icon, 2 + icon->w / 2, 58);
        canvas_draw_str(canvas, icon->w + 2, 62, ammo);
    }

    int32_t timer = gtf_rampage_timer(game) ? (int32_t)gtf_rampage_timer(game) : game->mode == ModeStory ? game->story.timer : game->job.timer;
    if(timer > 0) {
        int secs = (int)(timer / TICKS_PER_SECOND);
        char t[16];
        snprintf(t, sizeof(t), "%d:%02d", secs / 60, secs % 60);
        bool urgent = secs < 10 && (game->tick / 4) % 2;
        canvas_set_color(canvas, urgent ? ColorWhite : ColorBlack);
        canvas_draw_rbox(canvas, 48, 11, 30, 10, 2);
        canvas_set_color(canvas, urgent ? ColorBlack : ColorWhite);
        if(urgent) canvas_draw_rframe(canvas, 48, 11, 30, 10, 2);
        canvas_draw_str_aligned(canvas, 63, 19, AlignCenter, AlignBottom, t);
        canvas_set_color(canvas, ColorBlack);
    }
    draw_radio(canvas, game);
    draw_controls(canvas, game);

    // Objective messages take over the bottom banner for a few seconds.
    const char* banner = game->message_timer > 0 ? game->message : game->area_name;
    static char house_banner[48];
    if(game->message_timer == 0) {
        for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
            float hx = gtf_houses[i].tx * TILE_SIZE + TILE_SIZE / 2, hy = gtf_houses[i].ty * TILE_SIZE + TILE_SIZE / 2;
            if(gtf_dist_sq(game->player.x, game->player.y, hx, hy) < 24 * 24) {
                char name[32];
                gtf_house_name(i, name, sizeof(name));
                snprintf(house_banner, sizeof(house_banner), "%s %s", gtf_house_owned(game, i) ? "Your" : "For sale:", name);
                banner = house_banner;
                break;
            }
        }
        for(int i = 0; i < GTF_SHOP_COUNT && banner != house_banner; i++) {
            float sx = gtf_shops[i].tx * TILE_SIZE + TILE_SIZE / 2, sy = gtf_shops[i].ty * TILE_SIZE + TILE_SIZE / 2;
            if(gtf_dist_sq(game->player.x, game->player.y, sx, sy) < 24 * 24) {
                banner = gtf_shop_name((ShopType)gtf_shops[i].type);
                break;
            }
        }
    }
    if(banner) {
        int w = canvas_string_width(canvas, banner) + 8;
        if(banner == house_banner && w > SCREEN_W && !strncmp(house_banner, "For sale: ", 10)) {
            // Long house names: "Sale:" instead of "For sale:" so the line fits.
            memmove(house_banner, house_banner + 4, strlen(house_banner + 4) + 1);
            house_banner[0] = 'S';
            w = canvas_string_width(canvas, banner) + 8;
        }
        int x = game->message_timer > 0 ? (SCREEN_W - w) / 2 : SCREEN_W - w;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, x, 53, w, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        if(game->message_timer > 0) canvas_draw_rframe(canvas, x + 1, 54, w - 2, 9, 2);
        canvas_draw_str(canvas, x + 4, 62, banner);
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_heli(Canvas* canvas, GTFGame* game, int cam_x, int cam_y) {
    Heli* h = &game->heli;
    if(!h->active) return;
    int sx = (int)h->x - cam_x, sy = (int)h->y - cam_y;
    Direction facing = fabsf(h->vx) > fabsf(h->vy) ? (h->vx > 0 ? DirRight : DirLeft) :
                                                     (h->vy > 0 ? DirDown : DirUp);
    const GTFSprite* s = &spr_heli[facing];

    // Ground shadow far below shows the altitude.
    canvas_set_bitmap_mode(canvas, true);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_xbm(canvas, sx - s->w / 2 + 7, sy - s->h / 2 + 10, s->w, s->h, s->shadow);

    // Searchlight sweeping around the player.
    int px = (int)game->player.x - cam_x, py = (int)game->player.y - cam_y;
    int r = 9 + (int)((game->tick / 3) % 3);
    for(int a = 0; a < 16; a++) {
        static const int8_t ring[16][2] = {
            {10, 0}, {9, 4}, {7, 7}, {4, 9}, {0, 10}, {-4, 9}, {-7, 7}, {-9, 4},
            {-10, 0}, {-9, -4}, {-7, -7}, {-4, -9}, {0, -10}, {4, -9}, {7, -7}, {9, -4}};
        if((a + game->tick / 2) % 2) canvas_draw_dot(canvas, px + ring[a][0] * r / 10, py + ring[a][1] * r / 10);
    }

    if(!on_screen(sx, sy, 16)) return;
    draw_sprite(canvas, s, sx, sy);

    // Rotor alternates between + and x to look like it spins.
    int rx = sx + (facing == DirLeft ? 1 : facing == DirRight ? -1 : 0);
    int ry = sy + (facing == DirUp ? 1 : facing == DirDown ? -1 : 0);
    for(int pass = 0; pass < 2; pass++) {
        canvas_set_color(canvas, pass == 0 ? ColorWhite : ColorBlack);
        int o = pass == 0 ? 1 : 0;
        if(game->tick % 2) {
            canvas_draw_line(canvas, rx - 9, ry - o, rx + 9, ry - o);
            canvas_draw_line(canvas, rx - 9, ry + o, rx + 9, ry + o);
            canvas_draw_line(canvas, rx - o, ry - 8, rx - o, ry + 8);
            canvas_draw_line(canvas, rx + o, ry - 8, rx + o, ry + 8);
        } else {
            canvas_draw_line(canvas, rx - 6 - o, ry - 6, rx + 6 - o, ry + 6);
            canvas_draw_line(canvas, rx - 6 + o, ry - 6, rx + 6 + o, ry + 6);
            canvas_draw_line(canvas, rx - 6 - o, ry + 6, rx + 6 - o, ry - 6);
            canvas_draw_line(canvas, rx - 6 + o, ry + 6, rx + 6 + o, ry - 6);
        }
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, rx, ry, 1);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_dot(canvas, rx, ry);
}

static void draw_tank(Canvas* canvas, GTFGame* game, int cam_x, int cam_y) {
    Tank* t = &game->tank;
    if(!t->active) return;
    int sx = (int)t->x - cam_x, sy = (int)t->y - cam_y;
    if(!on_screen(sx, sy, 16)) return;
    draw_sprite(canvas, &spr_tank[t->dir], sx, sy);

    int bx = sx + (int)(t->aim_x * 9), by = sy + (int)(t->aim_y * 9);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, sx, sy, 4);
    for(int o = -1; o <= 1; o++) {
        canvas_draw_line(canvas, sx + o, sy, bx + o, by);
        canvas_draw_line(canvas, sx, sy + o, bx, by + o);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, sx, sy, 3);
    canvas_draw_line(canvas, sx, sy, bx, by);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, sx, sy);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_alert(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - 1, sy - 11, 3, 8);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, sx, sy - 10, sx, sy - 7);
    canvas_draw_dot(canvas, sx, sy - 5);
}

// Marker over an on-screen objective, or an arrow at the screen edge pointing to it.
static void draw_objective(Canvas* canvas, GTFGame* game, int cam_x, int cam_y) {
    float wx, wy;
    if(!gtf_story_target(game, &wx, &wy) && !gtf_job_target(game, &wx, &wy)) return;
    int sx = (int)wx - cam_x, sy = (int)wy - cam_y;
    if(sx >= 4 && sx < SCREEN_W - 4 && sy >= 14 && sy < SCREEN_H - 12) {
        int bob = (int)((game->tick / 3) % 4);
        draw_outlined_arrow(canvas, sx, sy - 6 - bob, DirDown, 3);
        return;
    }
    int cx = SCREEN_W / 2, cy = SCREEN_H / 2;
    int dx = sx - cx, dy = sy - cy;
    Direction d;
    int ax, ay;
    if(abs(dx) * 2 > abs(dy) * 4) {
        d = dx > 0 ? DirRight : DirLeft;
        ax = dx > 0 ? SCREEN_W - 3 : 2;
        ay = cy + dy * (SCREEN_W / 2 - 3) / (abs(dx) ? abs(dx) : 1);
    } else {
        d = dy > 0 ? DirDown : DirUp;
        ay = dy > 0 ? SCREEN_H - 14 : 13;
        ax = cx + dx * (SCREEN_H / 2 - 13) / (abs(dy) ? abs(dy) : 1);
    }
    if(ax < 6) ax = 6;
    if(ax > SCREEN_W - 7) ax = SCREEN_W - 7;
    if(ay < 15) ay = 15;
    if(ay > SCREEN_H - 14) ay = SCREEN_H - 14;
    if((game->tick / 4) % 4) draw_outlined_arrow(canvas, ax, ay, d, 4);
}

static void draw_window_grid(Canvas* canvas, int x, int y, int w, int h) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, x, y, w, h);
    canvas_set_color(canvas, ColorWhite);
    for(int wy = y + 2; wy < y + h - 1; wy += 3) {
        for(int wx = x + 1; wx < x + w - 1; wx += 2) {
            if(hash2(wx, wy) % 3) canvas_draw_dot(canvas, wx, wy);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_skyline(Canvas* canvas, int ground) {
    // Blocks between the gate and the tower, and right of the tower.
    static const int8_t blocks[][3] = {
        {44, 18, 8}, {52, 26, 7}, {59, 14, 9}, {68, 22, 6}, {74, 30, 9}, {83, 16, 7},
        {90, 24, 8}, {98, 19, 9}, {123, 15, 5},
    };
    for(size_t i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++) {
        draw_window_grid(canvas, blocks[i][0], ground - blocks[i][1], blocks[i][2], blocks[i][1]);
    }

    // Brandenburger Tor.
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 4, ground - 22, 36, 5);
    canvas_draw_line(canvas, 3, ground - 23, 40, ground - 23);
    for(int c = 0; c < 6; c++) canvas_draw_box(canvas, 5 + c * 6, ground - 17, 3, 17);
    canvas_draw_box(canvas, 18, ground - 27, 8, 4);
    canvas_draw_line(canvas, 17, ground - 29, 20, ground - 29);
    canvas_draw_line(canvas, 24, ground - 29, 27, ground - 29);
    canvas_draw_dot(canvas, 22, ground - 30);

    // Fernsehturm.
    int tx = 115;
    canvas_draw_box(canvas, tx - 2, ground - 10, 5, 10);
    canvas_draw_box(canvas, tx - 1, ground - 32, 3, 22);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, tx, ground - 36, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_disc(canvas, tx, ground - 36, 6);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_line(canvas, tx - 5, ground - 36, tx + 5, ground - 36);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, tx - 1, ground - 46, 3, 4);
    canvas_draw_line(canvas, tx, ground - 54, tx, ground - 46);

    canvas_draw_line(canvas, 0, ground, SCREEN_W - 1, ground);
}

static const char* const TIPS[] = {
    "Tip: stand in a park\nto heal.",
    "Tip: hold the opposite\ndirection to brake.",
    "Tip: people run if they\nsee your gun.",
    "Tip: guns wait at\nCheckpoint Charlie.",
    "Tip: four stars bring\na helicopter.",
    "Tip: five stars bring\nthe army.",
    "Tip: cops can't bust\nyou while you drive.",
    "Tip: Waffen Kurt sells\nguns and body armor.",
    "Tip: Lack & Go garages\nclear your stars.",
    "Tip: an Imbiss doener\nheals you up.",
    "Tip: safehouses save\nyour money and guns.",
    "Tip: tap Back to switch\nweapons, hold for menu.",
    "Tip: buy a house at Kiez\nImmobilien to park cars.",
    "Tip: 25 cars to collect.\nThe best are the rarest.",
    "Tip: spot a Hyperion?\nIt tops 225 km/h.",
    "Tip: hold Back for Odd\nJobs: taxi, food, justice.",
    "Tip: 50 packages are\nhidden around Berlin.",
    "Tip: smoking car? Get to\nLack & Go, or get out!",
    "Tip: bikes can cut\nthrough the parks.",
    "Tip: cops can't follow\nyou onto the lakes.",
};

static void draw_title(Canvas* canvas, GTFGame* game) {
    canvas_set_color(canvas, ColorBlack);
    draw_skyline(canvas, 52);
    canvas_set_font(canvas, FontPrimary);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 2, 1, 102, 22, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 2, 1, 102, 22, 3);
    canvas_draw_str_aligned(canvas, 53, 3, AlignCenter, AlignTop, "GRAND THEFT");
    canvas_draw_str_aligned(canvas, 53, 12, AlignCenter, AlignTop, "FLIPPER: BERLIN");

    // Free RAM in KB, top right: handy for working out "won't open" or freezes on a device.
    char ram[12];
    unsigned kb = (unsigned)(memmgr_get_free_heap() / 1024);
    snprintf(ram, sizeof(ram), "%uK", kb > 999 ? 999 : kb);
    canvas_set_font(canvas, FontSecondary);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 106, 1, 21, 10, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 106, 1, 21, 10, 2);
    canvas_draw_str_aligned(canvas, 116, 9, AlignCenter, AlignBottom, ram);
    canvas_set_font(canvas, FontPrimary);

    // A tip, changing every few seconds.
    const char* tip = TIPS[(game->tip + game->tick / 80) % (sizeof(TIPS) / sizeof(TIPS[0]))];
    canvas_set_font(canvas, FontSecondary);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 2, 27, 124, 22, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 2, 27, 124, 22, 3);
    draw_lines(canvas, 6, 36, tip, 9);

    canvas_draw_box(canvas, 0, 53, SCREEN_W, 11);
    int car_x = (int)((game->tick * 2) % 160) - 16;
    draw_sprite(canvas, gtf_car_sprite(0, DirRight), car_x, 58);
    if((game->tick / 8) % 2) {
        canvas_set_font(canvas, FontSecondary);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, "Press OK or Down");
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_menu(Canvas* canvas, GTFGame* game) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, "GRAND THEFT FLIPPER");
    canvas_set_font(canvas, FontSecondary);

    const char* labels[MENU_MAX_ITEMS];
    int n = gtf_menu_options(game, labels);
    int first = game->menu_scroll;
    if(first > 0) draw_arrow(canvas, 116, 11, DirUp, 2);
    if(first + 5 < n) draw_arrow(canvas, 116, 52, DirDown, 2);
    for(int i = first; i < n && i < first + 5; i++) {
        int y = 10 + (i - first) * 9;
        if(i == game->menu_selection) {
            canvas_draw_rbox(canvas, 22, y, 84, 9, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, 22, y, 84, 9, 2);
        }
        canvas_draw_str_aligned(canvas, 64, y + 1, AlignCenter, AlignTop, labels[i]);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Map (c) OpenStreetMap");
    if(game->cheat_note && game->tick < game->cheat_note_until) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, 8, 22, 112, 20, 3);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rframe(canvas, 9, 23, 110, 18, 2);
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignTop, "CHEAT");
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignTop, game->cheat_note);
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_end(Canvas* canvas, GTFGame* game) {
    canvas_set_color(canvas, ColorBlack);
    draw_skyline(canvas, 64);
    canvas_draw_box(canvas, 0, 14, SCREEN_W, 18);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 64, 23, AlignCenter, AlignCenter, game->state == GameStateDead ? "W A S T E D" : "B U S T E D");
    canvas_set_font(canvas, FontSecondary);
    char score_str[40];
    const char* next = game->mode != ModeClassic ? "OK: menu" :
                       game->state == GameStateDead ? "OK: hospital" : "OK: police";
    char cash[16];
    gtf_format_money(cash, sizeof(cash), (uint32_t)(game->player.money > 0 ? game->player.money : 0));
    snprintf(score_str, sizeof(score_str), "%s  -  %s", cash, next);
    canvas_draw_rbox(canvas, 6, 36, 116, 11, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 6, 36, 116, 11, 2);
    canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignTop, score_str);
}


static void draw_briefing(Canvas* canvas, GTFGame* game) {
    const Mission* m = gtf_story_mission_loaded(game);
    char title[32];
    snprintf(title, sizeof(title), "%d. %s", game->story.mission + 1, m ? m->title : "");
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 11);
    canvas_set_font(canvas, FontPrimary);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, 3, 9, title);
    if(game->story.page == 0 && canvas_string_width(canvas, title) < 108) {
        // Arrows when Left/Right can pick another mission you've reached.
        if(gtf_story_can_pick(game, -1)) draw_arrow(canvas, 114, 5, DirLeft, 2);
        if(gtf_story_can_pick(game, 1)) draw_arrow(canvas, 122, 5, DirRight, 2);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    draw_lines(canvas, 3, 21, gtf_story_page(game, game->story.page), 9);

    int pages = gtf_story_pages_loaded(game);
    if(pages < 1) pages = 1;
    for(int i = 0; i < pages; i++) {
        if(i == game->story.page) {
            canvas_draw_disc(canvas, 4 + i * 6, 60, 2);
        } else {
            canvas_draw_circle(canvas, 4 + i * 6, 60, 2);
        }
    }
    canvas_draw_str_aligned(
        canvas, 126, 63, AlignRight, AlignBottom, game->story.page + 1 < pages ? "OK: next" : "OK: start");
}

static void draw_banner_screen(Canvas* canvas, const char* title, const char* line1, const char* line2) {
    canvas_set_color(canvas, ColorBlack);
    draw_skyline(canvas, 64);
    canvas_draw_box(canvas, 0, 6, SCREEN_W, 18);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 15, AlignCenter, AlignCenter, title);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_rbox(canvas, 6, 27, 116, 21, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 6, 27, 116, 21, 2);
    canvas_draw_str_aligned(canvas, 64, 29, AlignCenter, AlignTop, line1);
    canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignTop, line2);
}

static void draw_story_screen(Canvas* canvas, GTFGame* game) {
    char line[32];
    switch(game->state) {
    case GameStateMissionPassed:
        snprintf(line, sizeof(line), "Reward: $%d", game->story.reward * 10);
        draw_banner_screen(canvas, "MISSION PASSED", line, "OK: continue");
        break;
    case GameStateMissionFailed:
        draw_banner_screen(canvas, "MISSION FAILED", game->story.fail_reason, "OK: retry  Back: menu");
        break;
    default:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 0, SCREEN_W, 12);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, "THE END");
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        draw_lines(
            canvas, 3, 22,
            "Kai, Dario and Ilse\nwatch the sun set over\nthe Wannsee. Berlin\nwill never forget.",
            9);
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, "Thanks for playing GTF");
        break;
    }
}

static const GTFSprite* shop_sign(ShopType type) {
    static const GTFSprite* const SIGNS[SHOP_TYPE_COUNT] = {
        &spr_sign_gun, &spr_sign_food, &spr_sign_spray, &spr_sign_hospital, &spr_sign_police, &spr_sign_safe,
        &spr_sign_realty, &spr_sign_dealer};
    return SIGNS[type];
}

static void draw_shop_markers(Canvas* canvas, GTFGame* game, int cam_x, int cam_y) {
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        int sx = gtf_shops[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_shops[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(!on_screen(sx, sy, 10)) continue;
        ShopType type = (ShopType)gtf_shops[i].type;
        if(type == ShopSpray) {
            // Garage door outline on the road.
            canvas_set_color(canvas, ColorBlack);
            for(int k = -8; k <= 8; k += 2) {
                canvas_draw_dot(canvas, sx + k, sy - 8);
                canvas_draw_dot(canvas, sx + k, sy + 8);
                canvas_draw_dot(canvas, sx - 8, sy + k);
                canvas_draw_dot(canvas, sx + 8, sy + k);
            }
        }
        bool here = game->shop_inside == i;
        canvas_set_color(canvas, here ? ColorBlack : ColorWhite);
        canvas_draw_rbox(canvas, sx - 6, sy - 6, 13, 13, 2);
        canvas_set_color(canvas, here ? ColorWhite : ColorBlack);
        canvas_draw_rframe(canvas, sx - 6, sy - 6, 13, 13, 2);
        if(!here && (game->tick / 8) % 2) canvas_draw_rframe(canvas, sx - 7, sy - 7, 15, 15, 3);
        canvas_set_color(canvas, ColorBlack);
        draw_sprite(canvas, shop_sign(type), sx, sy);
    }
}

static void draw_house_markers(Canvas* canvas, GTFGame* game, int cam_x, int cam_y) {
    for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
        int sx = gtf_houses[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_houses[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(!on_screen(sx, sy, 10)) continue;
        bool mine = gtf_house_owned(game, i);
        canvas_set_color(canvas, mine ? ColorBlack : ColorWhite);
        canvas_draw_rbox(canvas, sx - 6, sy - 6, 13, 13, 2);
        canvas_set_color(canvas, mine ? ColorWhite : ColorBlack);
        canvas_draw_rframe(canvas, sx - 6, sy - 6, 13, 13, 2);
        if(mine) {
            canvas_set_bitmap_mode(canvas, true);
            canvas_draw_xbm(canvas, sx - spr_sign_home.w / 2, sy - spr_sign_home.h / 2, spr_sign_home.w, spr_sign_home.h, spr_sign_home.mask);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_xbm(canvas, sx - spr_sign_home.w / 2, sy - spr_sign_home.h / 2, spr_sign_home.w, spr_sign_home.h, spr_sign_home.ink);
        } else {
            canvas_set_color(canvas, ColorBlack);
            draw_sprite(canvas, &spr_sign_sale, sx, sy);
        }
    }
}

static void draw_mini_map(Canvas* canvas, int x0, int y0, int w, int h, int tx, int ty, bool blink) {
    const int row_bytes = (GTF_OVERVIEW_W + 7) / 8;
    const uint8_t* overview = gtf_overview();
    int cx = tx / GTF_OVERVIEW_SCALE - w / 2, cy = ty / GTF_OVERVIEW_SCALE - h / 2;
    uint8_t row[8];
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x0, y0, w, h);
    canvas_set_bitmap_mode(canvas, true);
    canvas_set_color(canvas, ColorBlack);
    for(int y = 0; y < h; y++) {
        int oy = cy + y;
        if(oy < 0 || oy >= GTF_OVERVIEW_H) continue;
        memset(row, 0, sizeof(row));
        for(int x = 0; x < w && x < 64; x++) {
            int ox = cx + x;
            if(ox < 0 || ox >= GTF_OVERVIEW_W) continue;
            if(overview && overview[oy * row_bytes + ox / 8] & (1 << (ox % 8))) row[x / 8] |= 1 << (x % 8);
        }
        canvas_draw_xbm(canvas, x0, y0 + y, w, 1, row);
    }
    canvas_draw_frame(canvas, x0 - 1, y0 - 1, w + 2, h + 2);
    int px = x0 + w / 2, py = y0 + h / 2;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, px, py, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_circle(canvas, px, py, 4);
    if(blink) canvas_draw_disc(canvas, px, py, 2);
}

static void draw_realty(Canvas* canvas, GTFGame* game) {
    int i = game->realty_sel;
    const GTFHouse* h = &gtf_houses[i];
    bool mine = gtf_house_owned(game, i);
    char buf[32];

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "Immobilien");
    canvas_set_font(canvas, FontSecondary);
    gtf_format_money(buf, sizeof(buf), (uint32_t)(game->player.money > 0 ? game->player.money : 0));
    canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);

    snprintf(buf, sizeof(buf), "%d/%d %s", i + 1, GTF_HOUSE_COUNT, gtf_house_kind(h->garage));
    canvas_draw_str(canvas, 2, 20, buf);
    canvas_draw_str(canvas, 2, 28, gtf_districts[h->district].name);
    snprintf(buf, sizeof(buf), "Garage: %d car%s", h->garage, h->garage == 1 ? "" : "s");
    canvas_draw_str(canvas, 2, 36, buf);
    canvas_draw_str(canvas, 2, 44, "Area");
    for(int k = 0; k < 5; k++) {
        int x = 24 + k * 6;
        if(k < (h->location + 1) / 2) {
            canvas_draw_box(canvas, x, 39, 5, 5);
        } else {
            canvas_draw_frame(canvas, x, 39, 5, 5);
        }
    }
    canvas_set_font(canvas, FontPrimary);
    if(mine) {
        canvas_draw_str(canvas, 2, 53, "OWNED");
    } else {
        gtf_format_money(buf, sizeof(buf), h->price);
        canvas_draw_str(canvas, 2, 53, buf);
    }
    canvas_set_font(canvas, FontSecondary);

    draw_mini_map(canvas, 80, 13, 46, 40, h->tx, h->ty, (game->tick / 4) % 2);

    canvas_draw_line(canvas, 0, 55, SCREEN_W - 1, 55);
    const char* hint = game->realty_note;
    char sell[32];
    if(!hint) {
        if(mine) {
            char resale[16];
            gtf_format_money(resale, sizeof(resale), gtf_house_resale(i));
            snprintf(sell, sizeof(sell), "OK: sell for %s", resale);
            hint = sell;
        } else {
            hint = "OK: buy  <>: x10  Back";
        }
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, hint);
}

static void draw_house(Canvas* canvas, GTFGame* game) {
    int i = game->house_open;
    const GTFHouse* h = &gtf_houses[i];
    char buf[32];

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 10);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    gtf_house_name(i, buf, sizeof(buf));
    canvas_draw_str(canvas, 2, 8, buf);
    snprintf(buf, sizeof(buf), "%d/%d", gtf_house_cars(game, i), h->garage);
    canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);

    int n = gtf_house_menu_items(game);
    int row_h = n > 5 ? 7 : 8;
    for(int k = 0; k < n; k++) {
        int y = 11 + k * row_h;
        bool sel = k == game->house_sel;
        if(sel) canvas_draw_rbox(canvas, 1, y, 126, row_h, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        if(k < h->garage) {
            uint8_t car = game->garage[i][k];
            snprintf(buf, sizeof(buf), "%d. %s", k + 1, car ? gtf_car_models[car - 1].name : "- empty -");
        } else {
            snprintf(buf, sizeof(buf), "Save game");
        }
        canvas_draw_str(canvas, 4, y + row_h - 1, buf);
        canvas_set_color(canvas, ColorBlack);
    }
    if(game->house_note) {
        int w = canvas_string_width(canvas, game->house_note) + 8;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, (SCREEN_W - w) / 2, 53, w, 11, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, (SCREEN_W - w) / 2, 53, w, 11, 2);
        canvas_draw_str(canvas, (SCREEN_W - w) / 2 + 4, 62, game->house_note);
    }
}

// Draws one sprite layer at double size.
static void draw_xbm_2x(Canvas* canvas, int x, int y, int w, int h, const uint8_t* bits) {
    int row_bytes = (w + 7) / 8;
    for(int j = 0; j < h; j++) {
        for(int i = 0; i < w; i++) {
            if(bits[j * row_bytes + i / 8] & (1 << (i % 8))) canvas_draw_box(canvas, x + i * 2, y + j * 2, 2, 2);
        }
    }
}

static void draw_bar(Canvas* canvas, int x, int y, int w, float value, float max) {
    canvas_draw_frame(canvas, x, y, w, 5);
    int fill = (int)((w - 2) * value / max);
    if(fill > w - 2) fill = w - 2;
    canvas_draw_box(canvas, x + 1, y + 1, fill, 3);
}

static void draw_dealer(Canvas* canvas, GTFGame* game) {
    int i = gtf_dealer_order[game->dealer_sel];
    const GTFCarModel* m = &gtf_car_models[i];
    char buf[32];

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "Autohaus");
    canvas_set_font(canvas, FontSecondary);
    gtf_format_money(buf, sizeof(buf), (uint32_t)(game->player.money > 0 ? game->player.money : 0));
    canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);

    // Showroom: the car side-on at double size, with a turntable line under it.
    const GTFSprite* s = gtf_car_sprite(i, DirRight);
    int px = 22 - s->w, py = 30 - s->h;
    canvas_set_color(canvas, ColorWhite);
    draw_xbm_2x(canvas, px, py, s->w, s->h, s->mask);
    canvas_set_color(canvas, ColorBlack);
    draw_xbm_2x(canvas, px, py, s->w, s->h, s->ink);
    canvas_draw_line(canvas, 2, 44, 42, 44);
    snprintf(buf, sizeof(buf), "%d/%d", game->dealer_sel + 1, GTF_DEALER_COUNT);
    canvas_draw_str_aligned(canvas, 22, 53, AlignCenter, AlignBottom, buf);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 46, 21, m->name);
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "%d km/h", (int)(m->top_speed * 45));
    canvas_draw_str(canvas, 46, 30, "Top");
    draw_bar(canvas, 64, 25, 24, m->top_speed, 5.0f);
    canvas_draw_str_aligned(canvas, 127, 30, AlignRight, AlignBottom, buf);
    canvas_draw_str(canvas, 46, 38, "Acc");
    draw_bar(canvas, 64, 33, 24, m->accel, 0.38f);
    snprintf(buf, sizeof(buf), "%s%s", gtf_rarity_names[m->rarity], m->kind == GTF_KIND_BIKE ? " bike" : "");
    canvas_draw_str(canvas, 46, 46, buf);

    int owned = 0;
    for(int h = 0; h < GTF_HOUSE_COUNT; h++) {
        for(int k = 0; k < MAX_GARAGE; k++) owned += game->garage[h][k] == i + 1;
    }
    if(owned) {
        snprintf(buf, sizeof(buf), "Own %d", owned);
        canvas_draw_str_aligned(canvas, 126, 46, AlignRight, AlignBottom, buf);
    }
    canvas_set_font(canvas, FontPrimary);
    gtf_format_money(buf, sizeof(buf), m->price);
    canvas_draw_str(canvas, 46, 54, buf);
    canvas_set_font(canvas, FontSecondary);

    canvas_draw_line(canvas, 0, 55, SCREEN_W - 1, 55);
    canvas_draw_str_aligned(
        canvas, 64, 63, AlignCenter, AlignBottom, game->dealer_note ? game->dealer_note : "OK: buy  Up/Down  Back");
}

static void draw_shop(Canvas* canvas, GTFGame* game) {
    ShopType type = (ShopType)gtf_shops[game->shop_open].type;
    const ShopItem* items;
    int n = gtf_shop_items(type, &items);
    Player* p = &game->player;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 16, 9, gtf_shop_name(type));
    canvas_set_font(canvas, FontSecondary);
    char money[16];
    gtf_format_money(money, sizeof(money), (uint32_t)(p->money > 0 ? p->money : 0));
    canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, money);
    canvas_draw_rbox(canvas, 1, 1, 12, 9, 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_bitmap_mode(canvas, true);
    const GTFSprite* sign = shop_sign(type);
    canvas_draw_xbm(canvas, 7 - sign->w / 2, 5 - sign->h / 2, sign->w, sign->h, sign->ink);

    for(int i = 0; i < n; i++) {
        int y = 13 + i * 8;
        bool sel = i == game->shop_sel;
        if(sel) canvas_draw_rbox(canvas, 1, y, 126, 8, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        canvas_draw_str(canvas, 4, y + 7, items[i].name);
        char price[16];
        bool fitted = items[i].kind == ItemCarMod && p->in_car && (game->cars[p->car_index].mods & items[i].value);
        if(fitted) {
            snprintf(price, sizeof(price), "fitted"); // in place of the price: no room for both
        } else {
            gtf_format_money(price, sizeof(price), items[i].price);
        }
        canvas_draw_str_aligned(canvas, 124, y + 7, AlignRight, AlignBottom, price);
        if(items[i].kind == ItemWeapon && p->ammo[items[i].value] > 0) {
            char owned[12];
            snprintf(owned, sizeof(owned), "%d", p->ammo[items[i].value]);
            canvas_draw_str_aligned(canvas, 92, y + 7, AlignRight, AlignBottom, owned);
        } else if(items[i].kind == ItemArmor && p->armor > 0) {
            char owned[12];
            snprintf(owned, sizeof(owned), "%d", p->armor);
            canvas_draw_str_aligned(canvas, 92, y + 7, AlignRight, AlignBottom, owned);
        }
        canvas_set_color(canvas, ColorBlack);
    }
    if(gtf_shop_can_rob(game)) {
        int y = 13 + n * 8;
        bool sel = game->shop_sel == n;
        if(sel) canvas_draw_rbox(canvas, 1, y, 126, 8, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        canvas_draw_str(canvas, 4, y + 7, game->robbed_until[game->shop_open] > game->tick ? "Rob the till (empty)" : "Rob the till!");
        canvas_set_color(canvas, ColorBlack);
        n++;
    }
    if((type == ShopFood || type == ShopHospital) && 13 + n * 8 + 8 <= 53) {
        char hp[16];
        snprintf(hp, sizeof(hp), "Health %d", p->health);
        canvas_draw_str(canvas, 4, 13 + n * 8 + 8, hp);
    }
    canvas_draw_line(canvas, 0, 54, SCREEN_W - 1, 54);
    canvas_draw_str_aligned(
        canvas, 64, 63, AlignCenter, AlignBottom, game->shop_note ? game->shop_note : "OK: buy   Back: leave");
}

// Map pin: a framed 7x7 tile with a 3x3 symbol inside.
static void map_glyph(Canvas* canvas, int x, int y, ShopType type) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 3, y - 3, 7, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x - 3, y - 3, 7, 7);
    switch(type) {
    case ShopGun:
        canvas_draw_dot(canvas, x - 1, y - 1);
        canvas_draw_dot(canvas, x + 1, y - 1);
        canvas_draw_dot(canvas, x, y);
        canvas_draw_dot(canvas, x - 1, y + 1);
        canvas_draw_dot(canvas, x + 1, y + 1);
        break;
    case ShopFood:
        canvas_draw_dot(canvas, x, y - 1);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_dot(canvas, x, y + 1);
        break;
    case ShopSpray:
        canvas_draw_frame(canvas, x - 1, y - 1, 3, 3);
        break;
    case ShopHospital:
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_line(canvas, x, y - 1, x, y + 1);
        canvas_draw_frame(canvas, x - 2, y - 2, 5, 5);
        break;
    case ShopPolice:
        canvas_draw_box(canvas, x - 1, y - 1, 3, 3);
        break;
    case ShopRealty:
        canvas_draw_dot(canvas, x - 1, y - 1);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_dot(canvas, x + 1, y + 1);
        break;
    case ShopDealer:
        canvas_draw_line(canvas, x - 1, y - 1, x + 1, y - 1);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_dot(canvas, x - 1, y + 1);
        canvas_draw_dot(canvas, x + 1, y + 1);
        break;
    default:
        canvas_draw_dot(canvas, x, y - 1);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_dot(canvas, x - 1, y + 1);
        canvas_draw_dot(canvas, x + 1, y + 1);
        break;
    }
}

#define MAP_TOP 10

static void draw_city_map(Canvas* canvas, GTFGame* game) {
    int mx = game->map_x, my = game->map_y;
    int view_h = SCREEN_H - MAP_TOP;
    const int row_bytes = (GTF_OVERVIEW_W + 7) / 8;
    const uint8_t* overview = gtf_overview();
    uint8_t row[SCREEN_W / 8];

    // Copy the visible part of the overview one row at a time.
    canvas_set_bitmap_mode(canvas, true);
    canvas_set_color(canvas, ColorBlack);
    for(int y = 0; y < view_h; y++) {
        int oy = my + y;
        if(oy < 0 || oy >= GTF_OVERVIEW_H) continue;
        memset(row, 0, sizeof(row));
        for(int x = 0; x < SCREEN_W; x++) {
            int ox = mx + x;
            if(ox < 0 || ox >= GTF_OVERVIEW_W) continue;
            if(overview && overview[oy * row_bytes + ox / 8] & (1 << (ox % 8))) row[x / 8] |= 1 << (x % 8);
        }
        canvas_draw_xbm(canvas, 0, MAP_TOP + y, SCREEN_W, 1, row);
    }

    const int scale = TILE_SIZE * GTF_OVERVIEW_SCALE;
    bool houses_only = game->map_filter == SHOP_TYPE_COUNT + 1;
    for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
        bool mine = gtf_house_owned(game, i);
        if(!houses_only && !(game->map_filter == 0 && mine)) continue;
        int x = gtf_houses[i].tx / GTF_OVERVIEW_SCALE - mx;
        int y = gtf_houses[i].ty / GTF_OVERVIEW_SCALE - my + MAP_TOP;
        if(x < 3 || x >= SCREEN_W - 3 || y < MAP_TOP + 3 || y >= SCREEN_H - 3) continue;
        canvas_set_color(canvas, mine ? ColorBlack : ColorWhite);
        canvas_draw_box(canvas, x - 3, y - 3, 7, 7);
        canvas_set_color(canvas, mine ? ColorWhite : ColorBlack);
        canvas_draw_frame(canvas, x - 3, y - 3, 7, 7);
        canvas_draw_dot(canvas, x, y - 1);
        canvas_draw_line(canvas, x - 1, y, x + 1, y);
        canvas_draw_line(canvas, x - 1, y + 1, x + 1, y + 1);
        canvas_set_color(canvas, ColorBlack);
    }
    for(int i = 0; i < GTF_SHOP_COUNT && !houses_only; i++) {
        if(game->map_filter && gtf_shops[i].type != game->map_filter - 1) continue;
        int x = gtf_shops[i].tx / GTF_OVERVIEW_SCALE - mx;
        int y = gtf_shops[i].ty / GTF_OVERVIEW_SCALE - my + MAP_TOP;
        if(x >= 3 && x < SCREEN_W - 3 && y >= MAP_TOP + 3 && y < SCREEN_H - 3) {
            map_glyph(canvas, x, y, (ShopType)gtf_shops[i].type);
        }
    }

    // U-Bahn stations and rampages (Classic mode), on "All places" or their own filter.
    bool ubahn = game->map_filter == 0 || game->map_filter == SHOP_TYPE_COUNT + 2;
    bool rampages = game->map_filter == 0 || game->map_filter == SHOP_TYPE_COUNT + 3;
    for(int i = 0; i < UBAHN_COUNT && ubahn && game->mode == ModeClassic; i++) {
        float lx, ly;
        gtf_place_xy(gtf_ubahn_name(i), &lx, &ly);
        int x = (int)lx / scale - mx, y = (int)ly / scale - my + MAP_TOP;
        if(x < 3 || x >= SCREEN_W - 3 || y < MAP_TOP + 3 || y >= SCREEN_H - 3) continue;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, x - 3, y - 3, 7, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_line(canvas, x - 1, y - 2, x - 1, y + 1);
        canvas_draw_line(canvas, x + 1, y - 2, x + 1, y + 1);
        canvas_draw_dot(canvas, x, y + 1);
        canvas_set_color(canvas, ColorBlack);
    }
    for(int i = 0; i < RAMPAGE_COUNT && rampages && game->mode == ModeClassic; i++) {
        if(game->rampage.done & (1 << i)) continue;
        float lx, ly;
        gtf_place_xy(gtf_rampage_place(i), &lx, &ly);
        int x = (int)lx / scale - mx, y = (int)ly / scale - my + MAP_TOP;
        if(x < 4 || x >= SCREEN_W - 4 || y < MAP_TOP + 4 || y >= SCREEN_H - 4) continue;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x - 4, y - 4, 9, 9);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, x - 4, y - 4, 9, 9);
        canvas_draw_xbm(canvas, x - 3, y - 3, 7, 7, SKULL);
    }

    float tx, ty;
    if(gtf_story_target(game, &tx, &ty) && (game->tick / 4) % 2) {
        int x = (int)tx / scale - mx, y = (int)ty / scale - my + MAP_TOP;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_circle(canvas, x, y, 4);
        canvas_draw_circle(canvas, x, y, 2);
    }

    int px = (int)game->player.x / scale - mx, py = (int)game->player.y / scale - my + MAP_TOP;
    // You: an arrow pointing the way you face, with a pulsing ring.
    static const int8_t TIP_DX[] = {0, 0, -3, 3};
    static const int8_t TIP_DY[] = {-3, 3, 0, 0};
    Direction facing = game->player.dir;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, px, py, 6);
    canvas_set_color(canvas, ColorBlack);
    if((game->tick / 3) % 2) canvas_draw_circle(canvas, px, py, 6);
    draw_arrow(canvas, px + TIP_DX[facing], py + TIP_DY[facing], facing, 3);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, MAP_TOP - 1);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    static const char* const FILTERS[MAP_FILTER_COUNT] = {
        "All places", "Guns", "Food", "Respray", "Hospitals", "Police", "Safehouses",
        "Estate agents", "Car dealers", "Houses", "U-Bahn", "Rampages"};
    canvas_draw_str(canvas, 2, 8, "MAP:");
    int fx = 24;
    if(game->map_filter && game->map_filter <= SHOP_TYPE_COUNT) {
        canvas_set_color(canvas, ColorWhite);
        map_glyph(canvas, fx + 3, 4, (ShopType)(game->map_filter - 1));
        fx += 9;
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, fx, 8, FILTERS[game->map_filter]);
    canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, "OK: next");
    canvas_set_color(canvas, ColorBlack);
}

// Rain streaks or snowflakes, inverted so they show on any background.
static void draw_weather(Canvas* canvas, GTFGame* game) {
    if(game->weather == WeatherClear) return;
    canvas_set_color(canvas, ColorXOR);
    for(int i = 0; i < 28; i++) {
        uint32_t h = hash2(i, 77);
        if(game->weather == WeatherRain) {
            int x = (int)((h % 160) + game->tick * 2) % 160 - 16;
            int y = (int)(((h >> 8) % 70) + game->tick * 5) % 70 - 4;
            canvas_draw_line(canvas, x, y, x + 1, y + 3);
        } else {
            int drift = (int)((game->tick / 6 + h) % 5) - 2;
            int x = (int)((h % 140) + drift) % 128;
            int y = (int)(((h >> 8) % 70) + game->tick) % 70 - 3;
            canvas_draw_dot(canvas, x, y);
            if(h & 1) canvas_draw_dot(canvas, x + 1, y);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void header(Canvas* canvas, const char* title, const char* right) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, title);
    canvas_set_font(canvas, FontSecondary);
    if(right) canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, right);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_jobs(Canvas* canvas, GTFGame* game) {
    char buf[40];
    header(canvas, "Odd Jobs", game->job.type != JobNone ? "on duty" : NULL);
    int rows = (JOB_COUNT - 1) + (game->job.type != JobNone ? 1 : 0);
    int first = game->jobs_sel > 3 ? game->jobs_sel - 3 : 0;
    if(first > 0) draw_arrow(canvas, 121, 14, DirUp, 2);
    if(first + 4 < rows) draw_arrow(canvas, 121, 51, DirDown, 2);
    for(int i = first; i < rows && i < first + 4; i++) {
        int y = 13 + (i - first) * 10;
        bool sel = i == game->jobs_sel;
        if(sel) canvas_draw_rbox(canvas, 1, y, 116, 10, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        if(i < JOB_COUNT - 1) {
            JobType t = (JobType)(i + 1);
            snprintf(buf, sizeof(buf), "%s%s", gtf_job_name(t), game->job.type == t ? " *" : "");
        } else {
            snprintf(buf, sizeof(buf), "End the shift");
        }
        canvas_draw_str(canvas, 4, y + 8, buf);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_line(canvas, 0, 54, SCREEN_W - 1, 54);
    const char* hint = game->jobs_note;
    if(!hint) hint = game->jobs_sel < JOB_COUNT - 1 ? gtf_job_needs((JobType)(game->jobs_sel + 1)) : "Stop and keep the cash";
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, hint);
}

// How much of the game is done: story missions count for half, hidden packages for a third,
// and collecting the cars on sale for the rest.
static int completion(GTFGame* game) {
    bool have[GTF_CAR_TYPES] = {false};
    int models = 0;
    for(int h = 0; h < GTF_HOUSE_COUNT; h++) {
        for(int k = 0; k < MAX_GARAGE; k++) {
            int t = game->garage[h][k] - 1;
            if(t >= 0 && t < GTF_CAR_TYPES && !have[t]) {
                have[t] = true;
                models++;
            }
        }
    }
    if(models > GTF_DEALER_COUNT) models = GTF_DEALER_COUNT;
    int pct = game->story.saved * 50 / gtf_mission_count + gtf_packages_found(game) * 30 / GTF_PACKAGE_COUNT +
              models * 20 / GTF_DEALER_COUNT;
    return pct > 100 ? 100 : pct;
}

// One line of the stats page. Built on demand so the page never needs every line in memory.
static void stats_row(GTFGame* game, int i, char* row, size_t size) {
    const Stats* st = &game->stats;
    char money[16];
    switch(i) {
    case 0:
        snprintf(row, size, "Free RAM  %u KB", (unsigned)(memmgr_get_free_heap() / 1024));
        break;
    case 1:
        snprintf(row, size, "Lowest free  %u KB", (unsigned)(memmgr_get_minimum_free_heap() / 1024));
        break;
    case 2:
        snprintf(row, size, "Completion  %d%%", completion(game));
        break;
    case 3:
        snprintf(row, size, "Play time  %luh %02lum", (unsigned long)(st->play_seconds / 3600), (unsigned long)(st->play_seconds / 60 % 60));
        break;
    case 4:
        // One tile is about 28 m and 8 pixels; distances are stored in hundredths of a pixel.
        snprintf(row, size, "Driven  %lu.%lu km", (unsigned long)(st->driven / 100 * 35 / 10000), (unsigned long)(st->driven / 100 * 35 / 1000 % 10));
        break;
    case 5:
        snprintf(row, size, "Walked  %lu.%lu km", (unsigned long)(st->walked / 100 * 35 / 10000), (unsigned long)(st->walked / 100 * 35 / 1000 % 10));
        break;
    case 6: snprintf(row, size, "Story missions  %d/%d", game->story.saved, gtf_mission_count); break;
    case 7: snprintf(row, size, "Packages  %d/%d", gtf_packages_found(game), GTF_PACKAGE_COUNT); break;
    case 8: snprintf(row, size, "Cars stolen  %u", st->cars_stolen); break;
    case 9: snprintf(row, size, "Cars blown up  %u", st->cars_blown_up); break;
    case 10: snprintf(row, size, "People wasted  %u", st->people_wasted); break;
    case 11: snprintf(row, size, "Cops wasted  %u", st->cops_wasted); break;
    case 12: snprintf(row, size, "Choppers downed  %u", st->helis_downed); break;
    case 13: snprintf(row, size, "Tanks destroyed  %u", st->tanks_destroyed); break;
    case 14: snprintf(row, size, "Taxi fares  %u", st->taxi_fares); break;
    case 15: snprintf(row, size, "Deliveries  %u", st->deliveries); break;
    case 16: snprintf(row, size, "Criminals caught  %u", st->criminals_caught); break;
    case 17: snprintf(row, size, "Stores robbed  %u", st->stores_robbed); break;
    case 18: snprintf(row, size, "Wasted %u  Busted %u", st->times_wasted, st->times_busted); break;
    case 19: snprintf(row, size, "Highest wanted  %u stars", st->max_wanted); break;
    default:
        gtf_format_money(money, sizeof(money), (uint32_t)(st->most_money > 0 ? st->most_money : 0));
        snprintf(row, size, "Most money  %s", money);
        break;
    }
}

static void draw_stats(Canvas* canvas, GTFGame* game) {
    char row[32];
    header(canvas, "Stats", NULL);
    for(int i = 0; i < 5 && game->stats_scroll + i < STATS_ROW_COUNT; i++) {
        stats_row(game, game->stats_scroll + i, row, sizeof(row));
        canvas_draw_str(canvas, 3, 21 + i * 9, row);
    }
    if(game->stats_scroll > 0) draw_arrow(canvas, 122, 14, DirUp, 2);
    if(game->stats_scroll + 5 < STATS_ROW_COUNT) draw_arrow(canvas, 122, 60, DirDown, 2);
}

static void draw_settings(Canvas* canvas, GTFGame* game) {
    static const char* const NAMES[5] = {"Vibration", "Loading music", "Car radio", "Weather", "Intro slideshow"};
    const bool values[5] = {
        game->settings.vibration, game->settings.music, game->settings.radio, game->settings.weather,
        game->settings.intro};
    header(canvas, "Settings", NULL);
    for(int i = 0; i < 5; i++) {
        int y = 11 + i * 9;
        bool sel = i == game->settings_sel;
        if(sel) canvas_draw_rbox(canvas, 1, y, 126, 9, 2);
        canvas_set_color(canvas, sel ? ColorWhite : ColorBlack);
        canvas_draw_str(canvas, 4, y + 8, NAMES[i]);
        canvas_draw_str_aligned(canvas, 124, y + 8, AlignRight, AlignBottom, values[i] ? "On" : "Off");
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "OK: toggle   Back: save");
}

void gtf_game_draw(GTFGame* game, Canvas* canvas) {
    canvas_clear(canvas);

    switch(game->state) {
    case GameStateLoading:
        gtf_loading_draw(canvas, game);
        return;
    case GameStateBriefing:
        draw_briefing(canvas, game);
        return;
    case GameStateMissionPassed:
    case GameStateMissionFailed:
    case GameStateStoryEnd:
        draw_story_screen(canvas, game);
        return;
    case GameStateTitle:
        draw_title(canvas, game);
        return;
    case GameStateShop:
        draw_shop(canvas, game);
        return;
    case GameStateMap:
        draw_city_map(canvas, game);
        return;
    case GameStateRealty:
        draw_realty(canvas, game);
        return;
    case GameStateHouse:
        draw_house(canvas, game);
        return;
    case GameStateDealer:
        draw_dealer(canvas, game);
        return;
    case GameStateJobs:
        draw_jobs(canvas, game);
        return;
    case GameStateStats:
        draw_stats(canvas, game);
        return;
    case GameStateControls:
        draw_controls_page(canvas);
        return;
    case GameStateAwards:
        draw_awards(canvas, game);
        return;
    case GameStateUBahn:
        draw_ubahn(canvas, game);
        return;
    case GameStateSettings:
        draw_settings(canvas, game);
        return;
    case GameStateMenu:
        draw_menu(canvas, game);
        return;
    case GameStateDead:
    case GameStateBusted:
        draw_end(canvas, game);
        return;
    case GameStateNoMap:
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 16, AlignCenter, AlignCenter, "Map file missing");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Reinstall gtf.fap so it can");
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignCenter, "unpack berlin.gtfmap");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "Back to exit");
        return;
    case GameStatePlaying:
        break;
    }

    int cam_x = game->camera_x;
    int cam_y = game->camera_y;

    vis_tx0 = cam_x / TILE_SIZE - 1;
    vis_ty0 = cam_y / TILE_SIZE - 1;
    for(int y = 0; y < VIS_H; y++) {
        for(int x = 0; x < VIS_W; x++) {
            vis[y][x] = gtf_get_tile(vis_tx0 + x, vis_ty0 + y);
        }
    }

    for(int y = 0; y < VIS_H; y++) {
        for(int x = 0; x < VIS_W; x++) {
            int tx = vis_tx0 + x, ty = vis_ty0 + y;
            draw_ground(canvas, tx * TILE_SIZE - cam_x, ty * TILE_SIZE - cam_y, tx, ty, vis[y][x], game->tick);
        }
    }

    draw_particles(canvas, game, cam_x, cam_y, true);

    for(int i = 0; i < GTF_PACKAGE_COUNT; i++) {
        if(gtf_package_found(game, i)) continue;
        int sx = gtf_packages[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_packages[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(on_screen(sx, sy, 6)) draw_sprite(canvas, &spr_package, sx, sy - (int)((game->tick / 5) % 2));
    }

    for(int i = 0; i < GTF_WEAPON_COUNT; i++) {
        if(game->weapon_timer[i] > 0) continue;
        int sx = gtf_weapon_spots[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_weapon_spots[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(!on_screen(sx, sy, 8)) continue;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, sx - 7, sy - 5, 15, 9, 2);
        canvas_set_color(canvas, ColorBlack);
        if((game->tick / 6) % 2) canvas_draw_rframe(canvas, sx - 7, sy - 5, 15, 9, 2);
        draw_sprite(canvas, &spr_gun, sx, sy - 1);
    }

    for(int level = 1; level <= 3; level++) draw_building_level(canvas, cam_x, cam_y, level);

    // Signs go over the buildings so a leaning roof never hides them.
    draw_shop_markers(canvas, game, cam_x, cam_y);
    draw_house_markers(canvas, game, cam_x, cam_y);

    // U-Bahn signs: a white U on black.
    for(int i = 0; i < UBAHN_COUNT; i++) {
        float ux, uy;
        if(!gtf_ubahn_marker(game, i, &ux, &uy)) continue;
        int sx = (int)ux - cam_x, sy = (int)uy - cam_y;
        if(!on_screen(sx, sy, 8)) continue;
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, sx - 4, sy - 4, 9, 9);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_line(canvas, sx - 2, sy - 2, sx - 2, sy + 2);
        canvas_draw_line(canvas, sx + 2, sy - 2, sx + 2, sy + 2);
        canvas_draw_line(canvas, sx - 1, sy + 2, sx + 1, sy + 2);
        canvas_set_color(canvas, ColorBlack);
    }

    // Police bribes: a star in a box.
    for(int i = 0; i < BRIBE_COUNT; i++) {
        float bx, by;
        if(!gtf_bribe_marker(game, i, &bx, &by)) continue;
        int sx = (int)bx - cam_x, sy = (int)by - cam_y - (int)((game->tick / 5) % 2);
        if(!on_screen(sx, sy, 8)) continue;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, sx - 6, sy - 5, 13, 11, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, sx - 6, sy - 5, 13, 11, 2);
        draw_sprite(canvas, &spr_star, sx, sy);
    }

    // Rampage skulls.
    for(int i = 0; i < RAMPAGE_COUNT; i++) {
        float rx, ry;
        if(!gtf_rampage_marker(game, i, &rx, &ry)) continue;
        int sx = (int)rx - cam_x, sy = (int)ry - cam_y - (int)((game->tick / 5) % 2);
        if(!on_screen(sx, sy, 8)) continue;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, sx - 5, sy - 5, 11, 11, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, sx - 5, sy - 5, 11, 11, 2);
        canvas_draw_xbm(canvas, sx - 3, sy - 3, 7, 7, SKULL);
    }

    for(int i = 0; i < GTF_PLANE_COUNT; i++) {
        int sx = gtf_plane_spots[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_plane_spots[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(on_screen(sx, sy, 14)) draw_sprite(canvas, &spr_plane, sx, sy);
    }

    draw_trees(canvas, cam_x, cam_y);

    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(!npc->active) continue;
        int sx = (int)npc->x - cam_x, sy = (int)npc->y - cam_y;
        if(!on_screen(sx, sy, 6)) continue;
        bool fleeing = npc->state == NpcFlee;
        draw_sprite(canvas, &spr_ped[(game->tick / (fleeing ? 3 : 6) + i) % 2][npc->dir], sx, sy);
        if(fleeing && npc->role == NpcRolePed && (game->tick / 4 + i) % 3) draw_alert(canvas, sx, sy);
        if(npc->role == NpcRoleFare && (game->tick / 6) % 2) {
            // A waving fare.
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_rbox(canvas, sx - 4, sy - 13, 9, 8, 2);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rframe(canvas, sx - 4, sy - 13, 9, 8, 2);
            canvas_draw_str(canvas, sx - 2, sy - 6, "$");
        }
    }

    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active) continue;
        int sx = (int)car->x - cam_x, sy = (int)car->y - cam_y;
        if(!on_screen(sx, sy, 10)) continue;
        draw_sprite(canvas, gtf_car_sprite(car->type, car->dir), sx, sy);
        if(car->fire) draw_sprite(canvas, (game->tick / 3) % 2 ? &spr_flame0 : &spr_flame1, sx, sy - 2);
    }

    for(int i = 0; i < MAX_COPS; i++) {
        Cop* cop = &game->cops[i];
        if(!cop->active) continue;
        int sx = (int)cop->x - cam_x, sy = (int)cop->y - cam_y;
        if(!on_screen(sx, sy, 10)) continue;
        if(cop->in_car) {
            draw_sprite(canvas, &spr_police[(game->tick / 3) % 2][cop->dir], sx, sy);
        } else {
            draw_sprite(canvas, &spr_cop[(game->tick / 6 + i) % 2][cop->dir], sx, sy);
        }
    }

    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(!b->active) continue;
        int sx = (int)b->x - cam_x, sy = (int)b->y - cam_y;
        if(!on_screen(sx, sy, 2)) continue;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, sx - 1, sy - 1, 4, 4);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, sx, sy, 2, 2);
    }

    if(!game->player.in_car) {
        bool moving = game->keys_held != 0;
        int frame = moving ? (game->player.anim / 4) % 2 : 0;
        draw_sprite(
            canvas, &spr_player[frame][game->player.dir], (int)game->player.x - cam_x,
            (int)game->player.y - cam_y);
    }

    draw_tank(canvas, game, cam_x, cam_y);
    draw_particles(canvas, game, cam_x, cam_y, false);
    draw_heli(canvas, game, cam_x, cam_y);
    draw_weather(canvas, game);
    draw_objective(canvas, game, cam_x, cam_y);
    draw_hud(canvas, game);
}
