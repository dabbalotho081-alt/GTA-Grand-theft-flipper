// Routes between landmarks and prints the first directions, with timings.
#include <stdio.h>
#include <time.h>
#include "../src/game.h"
void plat_save(const void* d, int n) {}
int plat_load(void* d, int n) { return 0; }
int main(void) {
    game_init(7);
    G.mode = MODE_FREE;
    const char* trips[][2] = {{"Alexanderplatz", "Brandenburger Tor"}, {"Hauptbahnhof", "Kottbusser Tor"},
                              {"Alexanderplatz", "Strandbad Wannsee"}, {"Spandauer Zitadelle", "BER Terminal 1"}};
    for(int t = 0; t < 4; t++) {
        float ax, ay, bx, by;
        place_xy(trips[t][0], &ax, &ay); place_xy(trips[t][1], &bx, &by);
        world_reset(ax, ay); G.state = S_PLAY;
        int c = car_spawn(GTF_MODEL_PENDLER, G.p.x, G.p.y, 0, DRIVER_NONE); G.p.car = c; G.cars[c].driver = DRIVER_PLAYER;
        clock_t t0 = clock();
        nav_set(bx, by, NAV_WAYPOINT);
        double ms = (clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
        float m, total; const char* onto;
        int turn = nav_next(&m, &onto, &total);
        int from; const int16_t *px, *py; int n = nav_path(&from, &px, &py);
        printf("%s -> %s: %.0f ms, %d cells, %.1f km; first: %s in %.0f m onto '%s'; start street '%s'\n", trips[t][0], trips[t][1], ms, n, total / 1000,
               turn == NAV_LEFT ? "left" : turn == NAV_RIGHT ? "right" : turn == NAV_ARRIVE ? "arrive" : "?", m, onto, street_name((int)(G.p.x / TILE), (int)(G.p.y / TILE)));
    }
}
