// Headless run of the whole game: scripted key presses, screenshots as PPM.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game.h"

static unsigned char save_buf[256];
static int save_len;
void plat_save(const void* d, int n) { memcpy(save_buf, d, n); save_len = n; }
int plat_load(void* d, int n) { if(save_len != n) return 0; memcpy(d, save_buf, n); return n; }

static void shot(const char* name) {
    const uint32_t* p = game_pixels();
    char path[256];
    snprintf(path, sizeof path, "test/out/%s.ppm", name);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", SW, SH);
    for(int i = 0; i < SW * SH; i++) {
        unsigned char rgb[3] = {p[i] & 255, (p[i] >> 8) & 255, (p[i] >> 16) & 255};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static int16_t abuf[800];
static void run(float secs, uint32_t keys) {
    for(int i = 0; i < (int)(secs * 60); i++) {
        game_frame(1 / 60.0f, keys);
        game_audio(abuf, 800, 48000);
    }
}
static void tap(uint32_t k) { run(1 / 60.0f, k); run(2 / 60.0f, 0); }

int main(int argc, char** argv) {
    game_init(1234);
    run(2, 0); shot("01_title");
    tap(KEY_ENTER); run(1, 0); shot("02_menu");
    tap(KEY_ENTER); run(0.5, 0); shot("03_brief");
    tap(KEY_ENTER); tap(KEY_ENTER); run(1, 0); shot("04_play");
    printf("state %d mission %d step %d target %d (%.0f,%.0f) player (%.0f,%.0f)\n", G.state, G.mission, G.step, G.has_target, G.tx, G.ty, G.p.x, G.p.y);
    run(3, KEY_UP); shot("05_walk");
    printf("after walk player (%.0f,%.0f)\n", G.p.x, G.p.y);
    // Find a car and get in.
    for(int i = 0; i < MAX_CARS; i++) if(G.cars[i].active && G.cars[i].health > 0 && !G.cars[i].tank && G.cars[i].model < 25) {
        G.p.x = G.cars[i].x + 8; G.p.y = G.cars[i].y; break; }
    tap(KEY_ENTER); run(0.5, 0);
    printf("in car %d\n", G.p.car);
    run(3, KEY_UP); shot("06_drive");
    run(1, KEY_UP | KEY_LEFT); run(1, KEY_UP | KEY_BRAKE | KEY_RIGHT); shot("07_drift");
    printf("car pos (%.0f,%.0f) speed %.0f\n", G.p.x, G.p.y, G.p.car >= 0 ? G.cars[G.p.car].vx : 0);
    set_wanted(3); run(8, KEY_UP); shot("08_wanted");
    int cops = 0; for(int i = 0; i < MAX_CARS; i++) cops += G.cars[i].active && G.cars[i].driver == DRIVER_COP;
    printf("cops %d wanted %d\n", cops, G.p.wanted);
    set_wanted(5); run(6, KEY_UP | KEY_RIGHT); shot("09_heli");
    printf("heli %d health %d state %d\n", G.heli.active, G.p.health, G.state);
    tap(KEY_MAP); run(0.3, 0); shot("10_map"); tap(KEY_MAP);
    tap(KEY_BACK); run(0.3, 0); shot("11_pause");
    // Teleport to the objective to pass mission 1.
    tap(KEY_BACK); set_wanted(0); G.p.health = 100;
    if(G.state == S_PLAY && G.mode == MODE_STORY) {
        if(G.p.car >= 0) { G.cars[G.p.car].x = G.tx; G.cars[G.p.car].y = G.ty; }
        G.p.x = G.tx; G.p.y = G.ty; run(0.5, 0);
    }
    shot("12_passed");
    printf("state %d (passed=%d) saved %d money %ld\n", G.state, S_PASSED, G.saved, G.p.money);
    // Every mission's briefing and steps load.
    for(int m = 0; m < mission_count(); m++) {
        Mission mm; int pages;
        if(!mission_load(m, &mm)) { printf("mission %d failed to load\n", m); return 1; }
        const char* t = briefing_page(m, 0, &pages);
        if(pages == 0 || !t[0]) printf("mission %d has no briefing\n", m);
        for(int s = 0; s < mm.steps; s++) { float x, y; if(mm.step[s].place && !place_xy(mm.step[s].place, &x, &y)) printf("missing place %s\n", mm.step[s].place); }
    }
    printf("%d missions ok\n", mission_count());
    return 0;
}
