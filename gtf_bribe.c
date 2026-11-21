#include "gtf_bribe.h"
#include "gtf_map.h"
#include "gtf_extras.h"

#define PICKUP_RADIUS 8
#define RESPAWN_TICKS (120 * TICKS_PER_SECOND)
#define FIND_RANGE 160
#define SEARCH_TILES 12

static const char* const PLACES[BRIBE_COUNT] = {
    "Mitte", "Kreuzberg", "Neukoelln", "Friedrichshain", "Prenzlauer Berg",
    "Wedding", "Schoeneberg", "Charlottenburg", "Lichtenberg", "Treptow",
};

// On the nearest road or street to the district's centre, once the map there is loaded.
static bool spot(GTFGame* game, int i, float* x, float* y) {
    if(game->bribe_x[i] || game->bribe_y[i]) {
        *x = game->bribe_x[i];
        *y = game->bribe_y[i];
        return true;
    }
    float px, py;
    gtf_place_xy(PLACES[i], &px, &py);
    if(gtf_dist_sq(px, py, game->player.x, game->player.y) > FIND_RANGE * FIND_RANGE) return false;
    int cx = (int)px / TILE_SIZE, cy = (int)py / TILE_SIZE;
    for(int r = 0; r <= SEARCH_TILES; r++) {
        for(int dy = -r; dy <= r; dy++) {
            for(int dx = -r; dx <= r; dx++) {
                if(abs(dx) != r && abs(dy) != r) continue;
                TileType t = gtf_get_tile(cx + dx, cy + dy);
                if(t != TileRoad && t != TileStreet) continue;
                game->bribe_x[i] = (int16_t)((cx + dx) * TILE_SIZE + TILE_SIZE / 2);
                game->bribe_y[i] = (int16_t)((cy + dy) * TILE_SIZE + TILE_SIZE / 2);
                *x = game->bribe_x[i];
                *y = game->bribe_y[i];
                return true;
            }
        }
    }
    return false;
}

bool gtf_bribe_marker(GTFGame* game, int i, float* x, float* y) {
    if(game->bribe_timer[i] > 0) return false;
    return spot(game, i, x, y);
}

void gtf_bribe_tick(GTFGame* game) {
    Player* p = &game->player;
    for(int i = 0; i < BRIBE_COUNT; i++) {
        if(game->bribe_timer[i] > 0) {
            game->bribe_timer[i]--;
            continue;
        }
        float x, y;
        if(p->wanted_level == 0 || !gtf_bribe_marker(game, i, &x, &y)) continue;
        if(gtf_dist_sq(p->x, p->y, x, y) > PICKUP_RADIUS * PICKUP_RADIUS) continue;
        gtf_set_wanted(game, p->wanted_level - 1);
        game->bribe_timer[i] = RESPAWN_TICKS;
        gtf_show_message(game, "Bribe! One star less");
        gtf_buzz(game, false);
    }
}
