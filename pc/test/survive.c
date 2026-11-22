#include <stdio.h>
#include "../src/game.h"
void plat_save(const void* d, int n) {}
int plat_load(void* d, int n) { return 0; }
int main(void) {
    game_init(5);
    for(int trial = 0; trial < 4; trial++) {
        float x, y; place_xy(trial & 1 ? "Brandenburger Tor" : "Alexanderplatz", &x, &y);
        G.mode = MODE_FREE; world_reset(x, y); G.state = S_PLAY; G.p.armor = 100;
        set_wanted(trial < 2 ? 3 : 5);
        int f = 0;
        for(; f < 60 * 120 && G.state == S_PLAY; f++) game_frame(1 / 60.0f, 0);
        printf("wanted %d: standing still lasted %.1f s (state %d)\n", trial < 2 ? 3 : 5, f / 60.0f, G.state);
    }
}
