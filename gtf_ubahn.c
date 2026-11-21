#include "gtf_ubahn.h"
#include "gtf_map.h"
#include "gtf_extras.h"

#define ENTER_RADIUS 6
#define LEAVE_RADIUS 14
#define FIND_RANGE 160
#define SEARCH_TILES 12
#define MIN_TILES 2 // keep the sign off the landmark itself, where missions and jobs send you

static const char* const STATIONS[UBAHN_COUNT] = {
    "Hauptbahnhof", "Alexanderplatz", "Friedrichstrasse", "Potsdamer Platz", "Zoologischer Garten",
    "Kottbusser Tor", "Hermannplatz", "Warschauer Strasse", "Olympiastadion", "Spandauer Zitadelle",
};

const char* gtf_ubahn_name(int i) {
    return STATIONS[i];
}

// The nearest pavement or street to a station (a couple of tiles off its centre), once the map
// around it is loaded.
static bool find_spot(GTFGame* game, int i, float* x, float* y, bool force) {
    if(game->ubahn_x[i] || game->ubahn_y[i]) {
        *x = game->ubahn_x[i];
        *y = game->ubahn_y[i];
        return true;
    }
    float px, py;
    gtf_place_xy(STATIONS[i], &px, &py);
    if(!force && gtf_dist_sq(px, py, game->player.x, game->player.y) > FIND_RANGE * FIND_RANGE) return false;
    int cx = (int)px / TILE_SIZE, cy = (int)py / TILE_SIZE;
    for(int r = MIN_TILES; r <= SEARCH_TILES; r++) {
        for(int dy = -r; dy <= r; dy++) {
            for(int dx = -r; dx <= r; dx++) {
                if(abs(dx) != r && abs(dy) != r) continue;
                TileType t = gtf_get_tile(cx + dx, cy + dy);
                if(t != TileFoot && t != TileStreet) continue;
                game->ubahn_x[i] = (int16_t)((cx + dx) * TILE_SIZE + TILE_SIZE / 2);
                game->ubahn_y[i] = (int16_t)((cy + dy) * TILE_SIZE + TILE_SIZE / 2);
                *x = game->ubahn_x[i];
                *y = game->ubahn_y[i];
                return true;
            }
        }
    }
    return false;
}

bool gtf_ubahn_marker(GTFGame* game, int i, float* x, float* y) {
    if(game->mode != ModeClassic) return false;
    return find_spot(game, i, x, y, false);
}

int gtf_ubahn_destination(GTFGame* game, int row) {
    return row < game->ubahn_from ? row : row + 1; // every station but the one you're at
}

// After a spawn or respawn on top of a sign: it doesn't open until you've walked off.
void gtf_ubahn_settle(GTFGame* game) {
    game->ubahn_inside = -1;
    for(int i = 0; i < UBAHN_COUNT; i++) {
        float x, y;
        if(find_spot(game, i, &x, &y, false) &&
           gtf_dist_sq(game->player.x, game->player.y, x, y) < LEAVE_RADIUS * LEAVE_RADIUS) {
            game->ubahn_inside = (int8_t)i;
            return;
        }
    }
}

void gtf_ubahn_tick(GTFGame* game) {
    Player* p = &game->player;
    if(game->ubahn_inside >= 0) {
        // Back on the street: you have to walk off before going in again.
        float x, y;
        if(!find_spot(game, game->ubahn_inside, &x, &y, false) ||
           gtf_dist_sq(p->x, p->y, x, y) > LEAVE_RADIUS * LEAVE_RADIUS) {
            game->ubahn_inside = -1;
        }
        return;
    }
    // Not from a car, and not in the middle of a rampage.
    if(game->mode != ModeClassic || p->in_car || game->rampage.active >= 0) return;
    for(int i = 0; i < UBAHN_COUNT; i++) {
        float x, y;
        if(!gtf_ubahn_marker(game, i, &x, &y)) continue;
        if(gtf_dist_sq(p->x, p->y, x, y) > ENTER_RADIUS * ENTER_RADIUS) continue;
        game->ubahn_inside = (int8_t)i;
        if(p->wanted_level > 0) {
            gtf_show_message(game, "U-Bahn: lose the cops first");
        } else if(game->job.type != JobNone) {
            gtf_show_message(game, "U-Bahn: not while on a job");
        } else {
            game->ubahn_from = (uint8_t)i;
            game->ubahn_sel = 0;
            game->ubahn_note = NULL;
            game->keys_held = 0;
            game->state = GameStateUBahn;
        }
        return;
    }
}

void gtf_ubahn_ride(GTFGame* game) {
    static char msg[40];
    Player* p = &game->player;
    if(p->money < UBAHN_FARE) {
        game->ubahn_note = "Not enough money";
        return;
    }
    int to = gtf_ubahn_destination(game, game->ubahn_sel);
    p->money -= UBAHN_FARE;
    float x, y;
    gtf_place_xy(STATIONS[to], &x, &y);
    gtf_map_focus(x, y);
    p->x = x;
    p->y = y;
    if(find_spot(game, to, &x, &y, true)) {
        p->x = x;
        p->y = y;
    }
    gtf_map_focus(p->x, p->y);
    game->cam_fx = p->x - SCREEN_W / 2;
    game->cam_fy = p->y - SCREEN_H / 2;
    game->ubahn_inside = (int8_t)to;
    game->shop_inside = -1;
    game->house_inside = -1;
    game->keys_held = 0;
    game->state = GameStatePlaying;
    snprintf(msg, sizeof(msg), "U %s  -$%d", STATIONS[to], UBAHN_FARE);
    gtf_show_message(game, msg);
}
