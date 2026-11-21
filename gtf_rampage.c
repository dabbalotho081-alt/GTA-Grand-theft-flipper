#include "gtf_rampage.h"
#include "gtf_map.h"
#include "gtf_extras.h"
#include "gtf_property.h"

#define START_RADIUS 7
#define SEARCH_TILES 12
#define FIND_RANGE 160 // the map around a marker is only loaded once you're this close
#define COOLDOWN_TICKS (10 * TICKS_PER_SECOND)

typedef struct {
    const char* place;
    WeaponType weapon;
    uint8_t ammo;
    uint8_t kills;
    uint8_t seconds;
    uint16_t reward;
} RampageDef;

static const RampageDef RAMPAGES[RAMPAGE_COUNT] = {
    {"Warschauer Strasse", WeaponPistol, 40, 6, 45, 1500},
    {"Kottbusser Tor", WeaponSMG, 99, 10, 60, 2500},
    {"Hermannplatz", WeaponShotgun, 40, 8, 60, 2500},
    {"Mauerpark", WeaponSMG, 99, 12, 75, 3000},
    {"Gesundbrunnen", WeaponShotgun, 40, 10, 75, 3000},
    {"Kurfuerstendamm", WeaponRocket, 12, 15, 90, 5000},
};

// Works out where a marker sits: the nearest pavement or street to the place, once the map
// around it is loaded. Returns false while it isn't known yet.
static bool spot(GTFGame* game, int i, float* x, float* y) {
    Rampage* r = &game->rampage;
    if(r->x[i] || r->y[i]) {
        *x = r->x[i];
        *y = r->y[i];
        return true;
    }
    float px, py;
    gtf_place_xy(RAMPAGES[i].place, &px, &py);
    if(gtf_dist_sq(px, py, game->player.x, game->player.y) > FIND_RANGE * FIND_RANGE) return false;
    int cx = (int)px / TILE_SIZE, cy = (int)py / TILE_SIZE;
    for(int rad = 0; rad <= SEARCH_TILES; rad++) {
        for(int dy = -rad; dy <= rad; dy++) {
            for(int dx = -rad; dx <= rad; dx++) {
                if(abs(dx) != rad && abs(dy) != rad) continue;
                TileType t = gtf_get_tile(cx + dx, cy + dy);
                if(t != TileFoot && t != TileStreet) continue;
                r->x[i] = (int16_t)((cx + dx) * TILE_SIZE + TILE_SIZE / 2);
                r->y[i] = (int16_t)((cy + dy) * TILE_SIZE + TILE_SIZE / 2);
                *x = r->x[i];
                *y = r->y[i];
                return true;
            }
        }
    }
    return false;
}

bool gtf_rampage_marker(GTFGame* game, int i, float* x, float* y) {
    const Rampage* r = &game->rampage;
    if(game->mode != ModeClassic || r->active >= 0 || (r->done & (1 << i))) return false;
    return spot(game, i, x, y);
}

const char* gtf_rampage_place(int i) {
    return RAMPAGES[i].place;
}

uint32_t gtf_rampage_timer(GTFGame* game) {
    return game->rampage.active >= 0 ? game->rampage.timer : 0;
}

void gtf_rampage_cancel(GTFGame* game) {
    game->rampage.active = -1;
    game->rampage.timer = 0;
}

static void start(GTFGame* game, int i) {
    static char msg[40];
    const RampageDef* d = &RAMPAGES[i];
    Rampage* r = &game->rampage;
    Player* p = &game->player;
    r->active = (int8_t)i;
    r->timer = (uint16_t)(d->seconds * TICKS_PER_SECOND);
    r->kills = 0;
    p->weapon = d->weapon;
    if(p->ammo[d->weapon] < d->ammo) p->ammo[d->weapon] = d->ammo;
    snprintf(msg, sizeof(msg), "RAMPAGE! Waste %d in %ds", d->kills, d->seconds);
    gtf_show_message(game, msg);
    gtf_buzz(game, true);
}

void gtf_rampage_tick(GTFGame* game) {
    static char msg[40];
    Rampage* r = &game->rampage;
    if(r->active >= 0) {
        const RampageDef* d = &RAMPAGES[r->active];
        if(r->kills >= d->kills) {
            char amount[16];
            gtf_format_money(amount, sizeof(amount), d->reward);
            snprintf(msg, sizeof(msg), "RAMPAGE PASSED! +%s", amount);
            game->player.money += d->reward;
            r->done |= (uint8_t)(1 << r->active);
            gtf_rampage_cancel(game);
            gtf_show_message(game, msg);
            gtf_buzz(game, true);
        } else if(r->timer > 0 && --r->timer == 0) {
            gtf_rampage_cancel(game);
            r->cooldown = COOLDOWN_TICKS;
            gtf_show_message(game, "Rampage failed!");
        }
        return;
    }
    if(r->cooldown > 0) {
        r->cooldown--;
        return;
    }
    Player* p = &game->player;
    if(game->mode != ModeClassic || game->job.type != JobNone || p->in_car) return;
    for(int i = 0; i < RAMPAGE_COUNT; i++) {
        float x, y;
        if(!gtf_rampage_marker(game, i, &x, &y)) continue;
        if(gtf_dist_sq(p->x, p->y, x, y) < START_RADIUS * START_RADIUS) {
            start(game, i);
            return;
        }
    }
}

void gtf_rampage_kill(GTFGame* game) {
    static char msg[32];
    Rampage* r = &game->rampage;
    if(r->active < 0) return;
    r->kills++;
    snprintf(msg, sizeof(msg), "Rampage: %d/%d", r->kills, RAMPAGES[r->active].kills);
    gtf_show_message(game, msg);
}
