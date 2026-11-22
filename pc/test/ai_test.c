// Watches the city's traffic and people for a while and reports how they behave.
#include <stdio.h>
#include "../src/game.h"
void plat_save(const void* d, int n) {}
int plat_load(void* d, int n) { return 0; }
static const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
int main(void) {
    game_init(3);
    float x, y;
    place_xy("Kottbusser Tor", &x, &y);
    G.mode = MODE_FREE;
    world_reset(x, y);
    G.state = S_PLAY;
    int samples = 0, cars_sum = 0, waiting_red = 0, moving = 0, on_crossing = 0, peds_sum = 0, ran_red = 0;
    int16_t was[MAX_PEDS] = {0};
    int16_t carh[MAX_CARS] = {0};
    for(int f = 0; f < 60 * 120; f++) {
        G.p.health = 100;
        for(int i = 0; i < MAX_PEDS; i++) was[i] = G.peds[i].active ? G.peds[i].health : 0;
        for(int i = 0; i < MAX_CARS; i++) carh[i] = G.cars[i].active ? G.cars[i].health : 0;
        game_frame(1 / 60.0f, 0);
        for(int i = 0; i < MAX_CARS; i++) if(G.cars[i].active && carh[i] > 0 && G.cars[i].health < carh[i]) {
            Car* c = &G.cars[i];
            printf("  t=%.1f car %d damaged %d->%d speed %.0f driver %d overtake %.1f think %.1f tile %d\n", f / 60.0f, i, carh[i], c->health, m_abs(c->vx) + m_abs(c->vy), c->driver, c->overtake, c->think, map_tile((int)(c->x / TILE), (int)(c->y / TILE)));
        }
        for(int i = 0; i < MAX_PEDS; i++) if(G.peds[i].active && was[i] > 0 && G.peds[i].health <= 0) {
            Ped* p = &G.peds[i];
            printf("  t=%.1f ped killed state %d wait %.1f dodge %.1f tile %d feature %d\n", f / 60.0f, p->state, p->wait, p->dodge, map_tile((int)(p->x / TILE), (int)(p->y / TILE)), PROP_FEATURE(tile_props((int)(p->x / TILE), (int)(p->y / TILE))));
            for(int k = 0; k < MAX_CARS; k++) { Car* c = &G.cars[k]; if(c->active && (c->x-p->x)*(c->x-p->x)+(c->y-p->y)*(c->y-p->y) < 15*15) printf("    car %d speed %.0f driver %d overtake %.1f think %.1f stuck %.1f\n", k, m_abs(c->vx)+m_abs(c->vy), c->driver, c->overtake, c->think, c->stuck); }
        }
        if(f % 30) continue;
        samples++;
        for(int i = 0; i < MAX_CARS; i++) {
            Car* c = &G.cars[i];
            if(!c->active || c->driver != DRIVER_AI) continue;
            cars_sum++;
            float sp = m_abs(c->vx) + m_abs(c->vy);
            if(sp > 5) moving++;
            int tx = (int)(c->x / TILE), ty = (int)(c->y / TILE);
            int nx = tx + DX[c->dir], ny = ty + DY[c->dir];
            if(!junction(tx, ty) && junction(nx, ny)) {
                int st = light_state(nx, ny, c->dir);
                if(st == LIGHT_RED && sp < 2) waiting_red++;
            }
            if(junction(tx, ty) && sp > 5 && light_state(tx, ty, c->dir) == LIGHT_RED && c->think <= 0) ran_red++;
        }
        for(int i = 0; i < MAX_PEDS; i++) {
            Ped* p = &G.peds[i];
            if(!p->active || p->health <= 0) continue;
            peds_sum++;
            uint8_t t = map_tile((int)(p->x / TILE), (int)(p->y / TILE));
            if(t == T_ROAD || t == T_STREET) on_crossing++;
        }
    }
    int damaged = 0, dead = 0;
    for(int i = 0; i < MAX_CARS; i++) if(G.cars[i].active && G.cars[i].health < 900) damaged++;
    for(int i = 0; i < MAX_PEDS; i++) if(G.peds[i].active && G.peds[i].health <= 0) dead++;
    printf("traffic: %.1f cars on average, %.0f%% moving, %d stops at red, %d inside a junction on red (cleared late)\n",
           (float)cars_sum / samples, 100.0f * moving / (cars_sum ? cars_sum : 1), waiting_red, ran_red);
    printf("people: %.1f on average, %.1f%% of sightings on a road (crossing), %d lying dead (hit by traffic), %d damaged cars\n",
           (float)peds_sum / samples, 100.0f * on_crossing / (peds_sum ? peds_sum : 1), dead, damaged);
    // A chase: three stars, sitting in a car.
    int c = car_spawn(GTF_MODEL_PENDLER, G.p.x, G.p.y, 0, DRIVER_PLAYER);
    G.p.car = c;
    set_wanted(3);
    float best = 1e9f;
    int stuck = 0;
    for(int f = 0; f < 60 * 40; f++) {
        G.p.health = 100;
        G.p.busted = 0;
        G.cars[c].health = 1000;
        game_frame(1 / 60.0f, 0);
        for(int i = 0; i < MAX_CARS; i++) {
            Car* k = &G.cars[i];
            if(!k->active || k->driver != DRIVER_COP) continue;
            float dx = k->x - G.p.x, dy = k->y - G.p.y, d = dx * dx + dy * dy;
            if(d < best) best = d;
        }
    }
    for(int i = 0; i < MAX_CARS; i++) if(G.cars[i].active && G.cars[i].driver == DRIVER_COP && G.cars[i].stuck > 1) stuck++;
    int officers = 0;
    for(int i = 0; i < MAX_PEDS; i++) if(G.peds[i].active && G.peds[i].kind == PED_COP && G.peds[i].health > 0) officers++;
    printf("police: closest car got to %.0f units, %d cars stuck at the end, %d officers on foot\n", m_sqrt(best), stuck, officers);
}
