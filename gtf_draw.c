#include "gtf.h"
#include "gtf_map.h"

static void draw_tile(Canvas* canvas, int sx, int sy, TileType type) {
    switch(type) {
    case TileRoad:
    case TileRoadH:
        // Road: dark with dashed center line
        canvas_set_color(canvas, ColorBlack);
        if(type == TileRoadH && (sx / TILE_SIZE) % 2 == 0) {
            canvas_draw_dot(canvas, sx + 3, sy + 3);
            canvas_draw_dot(canvas, sx + 4, sy + 3);
        } else if(type == TileRoad && (sy / TILE_SIZE) % 2 == 0) {
            canvas_draw_dot(canvas, sx + 3, sy + 3);
            canvas_draw_dot(canvas, sx + 3, sy + 4);
        }
        break;
    case TileSidewalk:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_dot(canvas, sx, sy);
        canvas_draw_dot(canvas, sx + 4, sy);
        canvas_draw_dot(canvas, sx, sy + 4);
        canvas_draw_dot(canvas, sx + 4, sy + 4);
        break;
    case TileBuilding:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, sx, sy, TILE_SIZE, TILE_SIZE);
        // Window pattern
        canvas_draw_dot(canvas, sx + 2, sy + 2);
        canvas_draw_dot(canvas, sx + 5, sy + 2);
        canvas_draw_dot(canvas, sx + 2, sy + 5);
        canvas_draw_dot(canvas, sx + 5, sy + 5);
        break;
    case TilePark:
        canvas_set_color(canvas, ColorBlack);
        // Tree pattern
        canvas_draw_dot(canvas, sx + 3, sy + 1);
        canvas_draw_dot(canvas, sx + 2, sy + 2);
        canvas_draw_dot(canvas, sx + 3, sy + 2);
        canvas_draw_dot(canvas, sx + 4, sy + 2);
        canvas_draw_dot(canvas, sx + 3, sy + 3);
        canvas_draw_dot(canvas, sx + 3, sy + 4);
        break;
    case TileWater:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, sx, sy, TILE_SIZE, TILE_SIZE);
        canvas_set_color(canvas, ColorWhite);
        // Wave pattern
        if((sx + sy) % 16 < 8) {
            canvas_draw_dot(canvas, sx + 2, sy + 3);
            canvas_draw_dot(canvas, sx + 5, sy + 5);
        }
        break;
    }
}

static void draw_player_on_foot(Canvas* canvas, int sx, int sy, Direction dir) {
    canvas_set_color(canvas, ColorBlack);
    // Body
    canvas_draw_box(canvas, sx - 1, sy - 2, 3, 5);
    // Head
    canvas_draw_box(canvas, sx - 1, sy - 3, 3, 2);
    // Direction indicator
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

static void draw_car(Canvas* canvas, int sx, int sy, Direction dir, bool is_police) {
    canvas_set_color(canvas, ColorBlack);
    switch(dir) {
    case DirUp:
    case DirDown:
        canvas_draw_box(canvas, sx - 2, sy - 3, 5, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_dot(canvas, sx - 1, dir == DirUp ? sy - 3 : sy + 3);
        canvas_draw_dot(canvas, sx + 1, dir == DirUp ? sy - 3 : sy + 3);
        if(is_police) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_dot(canvas, sx - 1, sy - 1);
            canvas_draw_dot(canvas, sx + 1, sy - 1);
        }
        break;
    case DirLeft:
    case DirRight:
        canvas_draw_box(canvas, sx - 3, sy - 2, 7, 5);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_dot(canvas, dir == DirLeft ? sx - 3 : sx + 3, sy - 1);
        canvas_draw_dot(canvas, dir == DirLeft ? sx - 3 : sx + 3, sy + 1);
        if(is_police) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_dot(canvas, sx - 1, sy - 1);
            canvas_draw_dot(canvas, sx - 1, sy + 1);
        }
        break;
    }
}

static void draw_npc(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 2, 3, 4);
}

static void draw_cop_on_foot(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, sx - 1, sy - 2, 3, 5);
    // Badge/hat
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, sx, sy - 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_dot(canvas, sx, sy - 3);
}

static void draw_bullet(Canvas* canvas, int sx, int sy) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_dot(canvas, sx, sy);
    canvas_draw_dot(canvas, sx + 1, sy);
}

static void draw_hud(Canvas* canvas, GTFGame* game) {
    // Health bar
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, 0, 50, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 0, 0, 50, 7);
    if(game->player.health > 0) {
        canvas_draw_box(canvas, 1, 1, (game->player.health * 48) / 100, 5);
    }

    // Wanted level stars
    for(int i = 0; i < 5; i++) {
        int sx = 54 + i * 8;
        if(i < game->player.wanted_level) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, sx, 0, 7, 7);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_dot(canvas, sx + 3, 1);
            canvas_draw_dot(canvas, sx + 1, 3);
            canvas_draw_dot(canvas, sx + 5, 3);
            canvas_draw_dot(canvas, sx + 3, 5);
        } else {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_frame(canvas, sx, 0, 7, 7);
        }
    }

    // Score
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 94, 0, 34, 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 94, 0, 34, 7);
    char score_str[8];
    snprintf(score_str, sizeof(score_str), "%d", game->player.score);
    canvas_draw_str_aligned(canvas, 110, 6, AlignCenter, AlignBottom, score_str);

    // Weapon indicator
    if(game->player.has_weapon) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 57, 24, 7);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 0, 57, 24, 7);
        char ammo_str[8];
        snprintf(ammo_str, sizeof(ammo_str), "G:%d", game->player.ammo);
        canvas_draw_str(canvas, 2, 63, ammo_str);
    }
}

void gtf_game_draw(GTFGame* game, Canvas* canvas) {
    canvas_clear(canvas);

    if(game->state == GameStateMenu) {
        canvas_set_color(canvas, ColorBlack);

        // Title
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignCenter, "GRAND THEFT");
        canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignCenter, "FLIPPER");

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignCenter, "- GTF -");

        // Menu options
        const char* options[] = {"Start Game", "Quit"};
        for(int i = 0; i < 2; i++) {
            int y = 46 + i * 10;
            if(i == game->menu_selection) {
                canvas_draw_box(canvas, 30, y - 6, 68, 9);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignCenter, options[i]);
            canvas_set_color(canvas, ColorBlack);
        }
        return;
    }

    if(game->state == GameStateDead || game->state == GameStateBusted) {
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        if(game->state == GameStateDead) {
            canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignCenter, "WASTED!");
        } else {
            canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignCenter, "BUSTED!");
        }
        canvas_set_font(canvas, FontSecondary);
        char score_str[32];
        snprintf(score_str, sizeof(score_str), "Score: %d", game->player.score);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, score_str);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignCenter, "OK to continue");
        return;
    }

    // Draw map tiles visible on screen
    int cam_x = game->camera_x;
    int cam_y = game->camera_y;

    int start_tx = cam_x / TILE_SIZE;
    int start_ty = cam_y / TILE_SIZE;
    int end_tx = (cam_x + SCREEN_W) / TILE_SIZE + 1;
    int end_ty = (cam_y + SCREEN_H) / TILE_SIZE + 1;

    for(int ty = start_ty; ty <= end_ty; ty++) {
        for(int tx = start_tx; tx <= end_tx; tx++) {
            int sx = tx * TILE_SIZE - cam_x;
            int sy = ty * TILE_SIZE - cam_y;
            if(sx > -TILE_SIZE && sx < SCREEN_W && sy > -TILE_SIZE && sy < SCREEN_H) {
                draw_tile(canvas, sx, sy, gtf_get_tile(tx, ty));
            }
        }
    }

    // Draw cars
    for(int i = 0; i < MAX_CARS; i++) {
        if(!game->cars[i].active) continue;
        int sx = (int)game->cars[i].x - cam_x;
        int sy = (int)game->cars[i].y - cam_y;
        if(sx > -10 && sx < SCREEN_W + 10 && sy > -10 && sy < SCREEN_H + 10) {
            draw_car(canvas, sx, sy, game->cars[i].dir, false);
        }
    }

    // Draw NPCs
    for(int i = 0; i < MAX_NPCS; i++) {
        if(!game->npcs[i].active) continue;
        int sx = (int)game->npcs[i].x - cam_x;
        int sy = (int)game->npcs[i].y - cam_y;
        if(sx > -5 && sx < SCREEN_W + 5 && sy > -5 && sy < SCREEN_H + 5) {
            draw_npc(canvas, sx, sy);
        }
    }

    // Draw cops
    for(int i = 0; i < MAX_COPS; i++) {
        if(!game->cops[i].active) continue;
        int sx = (int)game->cops[i].x - cam_x;
        int sy = (int)game->cops[i].y - cam_y;
        if(sx > -10 && sx < SCREEN_W + 10 && sy > -10 && sy < SCREEN_H + 10) {
            if(game->cops[i].in_car) {
                draw_car(canvas, sx, sy, game->cops[i].dir, true);
            } else {
                draw_cop_on_foot(canvas, sx, sy);
            }
        }
    }

    // Draw bullets
    for(int i = 0; i < MAX_BULLETS; i++) {
        if(!game->bullets[i].active) continue;
        int sx = (int)game->bullets[i].x - cam_x;
        int sy = (int)game->bullets[i].y - cam_y;
        if(sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H) {
            draw_bullet(canvas, sx, sy);
        }
    }

    // Draw player
    if(!game->player.in_car) {
        int px = (int)game->player.x - cam_x;
        int py = (int)game->player.y - cam_y;
        draw_player_on_foot(canvas, px, py, game->player.dir);
    }

    draw_hud(canvas, game);
}
