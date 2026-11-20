#include "gtf.h"
#include "gtf_map.h"

static bool is_lane(TileType t) {
    return t == TileRoad || t == TileStreet;
}

static void draw_edges(Canvas* canvas, int sx, int sy, int tx, int ty, bool (*same)(TileType)) {
    if(!same(gtf_get_tile(tx, ty - 1))) canvas_draw_line(canvas, sx, sy, sx + 7, sy);
    if(!same(gtf_get_tile(tx, ty + 1))) canvas_draw_line(canvas, sx, sy + 7, sx + 7, sy + 7);
    if(!same(gtf_get_tile(tx - 1, ty))) canvas_draw_line(canvas, sx, sy, sx, sy + 7);
    if(!same(gtf_get_tile(tx + 1, ty))) canvas_draw_line(canvas, sx + 7, sy, sx + 7, sy + 7);
}

static bool is_building(TileType t) {
    return t == TileBuilding;
}

static bool is_not_lane_edge(TileType t) {
    // Curbs are drawn between lanes and buildings or water, not toward sidewalks.
    return is_lane(t) || t == TileFoot || t == TilePark || t == TileApron || t == TileRunway;
}

static bool is_runway(TileType t) {
    return t == TileRunway;
}

static void draw_tile(Canvas* canvas, int sx, int sy, int tx, int ty, TileType type) {
    canvas_set_color(canvas, ColorBlack);
    switch(type) {
    case TileRoad:
        draw_edges(canvas, sx, sy, tx, ty, is_not_lane_edge);
        // Lane markings run along whichever axis the road continues.
        if(is_lane(gtf_get_tile(tx - 1, ty)) && is_lane(gtf_get_tile(tx + 1, ty)) && (tx % 2 == 0)) {
            if(!is_lane(gtf_get_tile(tx, ty - 1)) || !is_lane(gtf_get_tile(tx, ty + 1))) {
                canvas_draw_line(canvas, sx + 2, sy + 3, sx + 4, sy + 3);
            }
        } else if(is_lane(gtf_get_tile(tx, ty - 1)) && is_lane(gtf_get_tile(tx, ty + 1)) && (ty % 2 == 0)) {
            if(!is_lane(gtf_get_tile(tx - 1, ty)) || !is_lane(gtf_get_tile(tx + 1, ty))) {
                canvas_draw_line(canvas, sx + 3, sy + 2, sx + 3, sy + 4);
            }
        }
        break;
    case TileStreet:
        draw_edges(canvas, sx, sy, tx, ty, is_not_lane_edge);
        break;
    case TileFoot:
        canvas_draw_dot(canvas, sx + 1, sy + 1);
        canvas_draw_dot(canvas, sx + 5, sy + 5);
        break;
    case TileBuilding:
        // Hatched roof with a solid outline where the block meets open ground.
        canvas_draw_line(canvas, sx, sy + 3, sx + 3, sy);
        canvas_draw_line(canvas, sx, sy + 7, sx + 7, sy);
        canvas_draw_line(canvas, sx + 4, sy + 7, sx + 7, sy + 4);
        draw_edges(canvas, sx, sy, tx, ty, is_building);
        break;
    case TilePark:
        if((tx + ty) % 2 == 0) {
            canvas_draw_disc(canvas, sx + 3, sy + 3, 2);
        } else {
            canvas_draw_dot(canvas, sx + 2, sy + 5);
            canvas_draw_dot(canvas, sx + 5, sy + 2);
        }
        break;
    case TileWater:
        canvas_draw_box(canvas, sx, sy, TILE_SIZE, TILE_SIZE);
        canvas_set_color(canvas, ColorWhite);
        if((tx + ty) % 2 == 0) {
            canvas_draw_line(canvas, sx + 1, sy + 3, sx + 3, sy + 3);
        } else {
            canvas_draw_line(canvas, sx + 4, sy + 6, sx + 6, sy + 6);
        }
        canvas_set_color(canvas, ColorBlack);
        break;
    case TileRunway:
        draw_edges(canvas, sx, sy, tx, ty, is_runway);
        if((tx + ty) % 3 == 0) canvas_draw_box(canvas, sx + 3, sy + 3, 2, 2);
        break;
    case TileApron:
        canvas_draw_dot(canvas, sx + 1, sy + 2);
        canvas_draw_dot(canvas, sx + 5, sy + 2);
        canvas_draw_dot(canvas, sx + 3, sy + 6);
        canvas_draw_dot(canvas, sx + 7, sy + 6);
        break;
    }
}

static void draw_plane(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - 2, sy - 8, 5, 17);
    canvas_draw_box(canvas, sx - 8, sy - 3, 17, 5);
    canvas_draw_box(canvas, sx - 4, sy + 4, 9, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 7, 3, 15);
    canvas_draw_box(canvas, sx - 7, sy - 2, 15, 3);
    canvas_draw_box(canvas, sx - 3, sy + 5, 7, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, sx, sy - 6);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_player_on_foot(Canvas* canvas, int sx, int sy, Direction dir) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - 2, sy - 4, 5, 8);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 3, 3, 6);
    canvas_set_color(canvas, ColorWhite);
    switch(dir) {
    case DirUp:
        canvas_draw_dot(canvas, sx, sy - 3);
        break;
    case DirDown:
        canvas_draw_dot(canvas, sx, sy + 2);
        break;
    case DirLeft:
        canvas_draw_dot(canvas, sx - 1, sy - 1);
        break;
    case DirRight:
        canvas_draw_dot(canvas, sx + 1, sy - 1);
        break;
    }
}

static void draw_car(Canvas* canvas, int sx, int sy, Direction dir, bool is_police, bool is_player) {
    bool vertical = dir == DirUp || dir == DirDown;
    int hw = vertical ? 2 : 3;
    int hh = vertical ? 3 : 2;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - hw - 1, sy - hh - 1, hw * 2 + 3, hh * 2 + 3);
    canvas_set_color(canvas, ColorBlack);
    if(is_player) {
        canvas_draw_frame(canvas, sx - hw, sy - hh, hw * 2 + 1, hh * 2 + 1);
        canvas_draw_dot(canvas, sx, sy);
    } else {
        canvas_draw_box(canvas, sx - hw, sy - hh, hw * 2 + 1, hh * 2 + 1);
    }

    // Headlights at the front.
    canvas_set_color(canvas, is_player ? ColorBlack : ColorWhite);
    int fx = dir == DirLeft ? sx - hw : (dir == DirRight ? sx + hw : sx);
    int fy = dir == DirUp ? sy - hh : (dir == DirDown ? sy + hh : sy);
    if(vertical) {
        canvas_draw_dot(canvas, fx - 1, fy);
        canvas_draw_dot(canvas, fx + 1, fy);
    } else {
        canvas_draw_dot(canvas, fx, fy - 1);
        canvas_draw_dot(canvas, fx, fy + 1);
    }

    if(is_police) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_dot(canvas, sx, sy);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_npc(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 2, 3, 4);
}

static void draw_cop_on_foot(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - 2, sy - 5, 5, 9);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 2, 3, 5);
    canvas_draw_line(canvas, sx - 2, sy - 3, sx + 2, sy - 3);
    canvas_draw_dot(canvas, sx, sy - 4);
}

static void draw_weapon_pickup(Canvas* canvas, int sx, int sy, uint32_t tick) {
    if((tick / 8) % 2) return;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, sx - 4, sy - 3, 8, 6);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, sx - 4, sy - 3, 8, 6);
    canvas_draw_line(canvas, sx - 2, sy - 1, sx + 2, sy - 1);
    canvas_draw_dot(canvas, sx - 2, sy);
    canvas_draw_dot(canvas, sx - 2, sy + 1);
}

static void draw_bullet(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx, sy, 2, 2);
}

static void draw_hud(Canvas* canvas, GTFGame* game) {
    canvas_set_font(canvas, FontSecondary);

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, 0, 50, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 0, 0, 50, 7);
    if(game->player.health > 0) {
        canvas_draw_box(canvas, 1, 1, (game->player.health * 48) / 100, 5);
    }

    for(int i = 0; i < 5; i++) {
        int sx = 54 + i * 8;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, sx, 0, 7, 7);
        canvas_set_color(canvas, ColorBlack);
        if(i < game->player.wanted_level) {
            canvas_draw_box(canvas, sx, 0, 7, 7);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_dot(canvas, sx + 3, 1);
            canvas_draw_dot(canvas, sx + 1, 3);
            canvas_draw_dot(canvas, sx + 5, 3);
            canvas_draw_dot(canvas, sx + 3, 5);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_frame(canvas, sx, 0, 7, 7);
        }
    }

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 94, 0, 34, 9);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 94, 0, 34, 9);
    char score_str[8];
    snprintf(score_str, sizeof(score_str), "%d", game->player.score);
    canvas_draw_str_aligned(canvas, 111, 8, AlignCenter, AlignBottom, score_str);

    if(game->player.has_weapon) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 54, 26, 10);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 0, 54, 26, 10);
        char ammo_str[8];
        snprintf(ammo_str, sizeof(ammo_str), "G:%d", game->player.ammo);
        canvas_draw_str(canvas, 2, 62, ammo_str);
    }

    if(game->area_name) {
        int w = canvas_string_width(canvas, game->area_name) + 6;
        int x = 128 - w;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, x, 54, w, 10);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, x, 54, w, 10);
        canvas_draw_str(canvas, x + 3, 62, game->area_name);
    }
}

static void draw_menu(Canvas* canvas, GTFGame* game) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, "GRAND THEFT FLIPPER");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 12, AlignCenter, AlignTop, "GTF: Berlin");

    const char* labels[3];
    int n = gtf_menu_options(game, labels);
    for(int i = 0; i < n; i++) {
        int y = 23 + i * 10;
        if(i == game->menu_selection) {
            canvas_draw_box(canvas, 30, y, 68, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, 64, y + 1, AlignCenter, AlignTop, labels[i]);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Map (c) OpenStreetMap");
}

void gtf_game_draw(GTFGame* game, Canvas* canvas) {
    canvas_clear(canvas);

    if(game->state == GameStateMenu) {
        draw_menu(canvas, game);
        return;
    }

    if(game->state == GameStateNoMap) {
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 16, AlignCenter, AlignCenter, "Map file missing");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Reinstall gtf.fap so it can");
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignCenter, "unpack berlin.gtfmap");
        canvas_draw_str_aligned(canvas, 64, 56, AlignCenter, AlignCenter, "Back to exit");
        return;
    }

    if(game->state == GameStateDead || game->state == GameStateBusted) {
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 64, 20, AlignCenter, AlignCenter,
            game->state == GameStateDead ? "WASTED!" : "BUSTED!");
        canvas_set_font(canvas, FontSecondary);
        char score_str[32];
        snprintf(score_str, sizeof(score_str), "Score: %d", game->player.score);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, score_str);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, "OK to continue");
        return;
    }

    int cam_x = game->camera_x;
    int cam_y = game->camera_y;

    for(int ty = cam_y / TILE_SIZE; ty <= (cam_y + SCREEN_H) / TILE_SIZE; ty++) {
        for(int tx = cam_x / TILE_SIZE; tx <= (cam_x + SCREEN_W) / TILE_SIZE; tx++) {
            draw_tile(canvas, tx * TILE_SIZE - cam_x, ty * TILE_SIZE - cam_y, tx, ty, gtf_get_tile(tx, ty));
        }
    }

    for(int i = 0; i < GTF_PLANE_COUNT; i++) {
        int sx = gtf_plane_spots[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_plane_spots[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(sx > -10 && sx < SCREEN_W + 10 && sy > -10 && sy < SCREEN_H + 10) {
            draw_plane(canvas, sx, sy);
        }
    }

    for(int i = 0; i < GTF_WEAPON_COUNT; i++) {
        if(game->weapon_timer[i] > 0) continue;
        int sx = gtf_weapon_spots[i].tx * TILE_SIZE + TILE_SIZE / 2 - cam_x;
        int sy = gtf_weapon_spots[i].ty * TILE_SIZE + TILE_SIZE / 2 - cam_y;
        if(sx > -5 && sx < SCREEN_W + 5 && sy > -5 && sy < SCREEN_H + 5) {
            draw_weapon_pickup(canvas, sx, sy, game->tick);
        }
    }

    for(int i = 0; i < MAX_NPCS; i++) {
        if(!game->npcs[i].active) continue;
        int sx = (int)game->npcs[i].x - cam_x;
        int sy = (int)game->npcs[i].y - cam_y;
        if(sx > -5 && sx < SCREEN_W + 5 && sy > -5 && sy < SCREEN_H + 5) {
            draw_npc(canvas, sx, sy);
        }
    }

    for(int i = 0; i < MAX_CARS; i++) {
        if(!game->cars[i].active) continue;
        int sx = (int)game->cars[i].x - cam_x;
        int sy = (int)game->cars[i].y - cam_y;
        if(sx > -10 && sx < SCREEN_W + 10 && sy > -10 && sy < SCREEN_H + 10) {
            bool mine = game->player.in_car && game->player.car_index == i;
            draw_car(canvas, sx, sy, game->cars[i].dir, false, mine);
        }
    }

    for(int i = 0; i < MAX_COPS; i++) {
        if(!game->cops[i].active) continue;
        int sx = (int)game->cops[i].x - cam_x;
        int sy = (int)game->cops[i].y - cam_y;
        if(sx > -10 && sx < SCREEN_W + 10 && sy > -10 && sy < SCREEN_H + 10) {
            if(game->cops[i].in_car) {
                draw_car(canvas, sx, sy, game->cops[i].dir, true, false);
            } else {
                draw_cop_on_foot(canvas, sx, sy);
            }
        }
    }

    for(int i = 0; i < MAX_BULLETS; i++) {
        if(!game->bullets[i].active) continue;
        int sx = (int)game->bullets[i].x - cam_x;
        int sy = (int)game->bullets[i].y - cam_y;
        if(sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H) {
            draw_bullet(canvas, sx, sy);
        }
    }

    if(!game->player.in_car) {
        draw_player_on_foot(
            canvas, (int)game->player.x - cam_x, (int)game->player.y - cam_y, game->player.dir);
    }

    draw_hud(canvas, game);
}
