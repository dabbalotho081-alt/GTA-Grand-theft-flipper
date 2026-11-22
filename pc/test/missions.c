// Plays every story mission by forcing each objective, to check every step type can finish.
#include <stdio.h>
#include <string.h>
#include "../src/game.h"
void plat_save(const void* d, int n) {}
int plat_load(void* d, int n) { return 0; }
static int16_t ab[800];
static void run(float secs, uint32_t keys) { for(int i = 0; i < (int)(secs * 60); i++) { game_frame(1 / 60.0f, keys); game_audio(ab, 800, 48000); } }

static void put_in(int car) {
    if(G.p.car >= 0) { G.cars[G.p.car].driver = DRIVER_NONE; G.p.car = -1; }
    G.p.x = G.cars[car].x + 4; G.p.y = G.cars[car].y;
    G.cars[car].driver = DRIVER_NONE;
    run(0.05f, 0); run(0.05f, KEY_ENTER); run(0.05f, 0);
}
static int vehicle_of(int kind, int rarity) {
    for(int m = GTF_CAR_MODEL_COUNT - 1; m >= 0; m--)
        if(gtf_car_models[m].kind == kind && gtf_car_models[m].rarity >= rarity) {
            float x, y; nearest_tile(G.p.x, G.p.y, 60, kind == GTF_KIND_BOAT ? TM(T_WATER) : TM(T_ROAD), &x, &y);
            return car_spawn(m, x, y, 0, DRIVER_NONE);
        }
    return -1;
}

int main(void) {
    game_init(99);
    int fails = 0;
    for(int mi = 0; mi < mission_count(); mi++) {
        story_start(mi); story_continue();
        for(int guard = 0; guard < 40 && G.state == S_PLAY; guard++) {
            const Step* s = &G.m.step[G.step];
            int step = G.step;
            G.p.health = 100;
            switch(s->type) {
            case 0: { // Goto
                if(s->need_car || s->vehicle || s->value || s->health) {
                    int kind = s->vehicle ? s->vehicle - 1 : 0;
                    int c = vehicle_of(kind, s->value);
                    put_in(c);
                }
                if(G.p.car >= 0) { Car* c = &G.cars[G.p.car]; c->x = G.tx; c->y = G.ty; c->vx = c->vy = 0; c->health = 1000; }
                G.p.x = G.tx; G.p.y = G.ty;
                run(0.1f, 0);
                break; }
            case 1: put_in(vehicle_of(0, s->value)); break;
            case 2: set_wanted(0); run(0.1f, 0); break;
            case 3: G.p.ammo[1] = 10; run(0.1f, 0); break;
            case 4: G.p.armor = 50; run(0.1f, 0); break;
            case 5: G.p.x = G.tx; G.p.y = G.ty; run(0.2f, 0);
                G.p.x += 150; // step back from the blasts
                for(int i = 0; i < MAX_PEDS; i++) if(G.peds[i].active && G.peds[i].kind == PED_TARGET && G.peds[i].health > 0) explode(G.peds[i].x, G.peds[i].y);
                run(0.2f, 0); break;
            case 6: run(0.5f, 0); if(G.heli.active) explode(G.heli.x, G.heli.y); run(0.1f, 0); break;
            case 7: if(G.target_car >= 0) { car_damage(G.target_car, 99999); run(3.5f, 0); } break;
            case 8: if(G.target_car >= 0) put_in(G.target_car); else printf("  no target car\n"); break;
            case 9: // a real player keeps moving and grabs health; the test just stays topped up
                for(int t = 0; t < (int)(s->time + 1) * 4; t++) { G.p.health = 100; G.p.busted = 0; if(G.p.car >= 0) { G.cars[G.p.car].health = 1000; G.cars[G.p.car].fire = 0; } run(0.25f, 0); }
                break;
            case 10: if(G.target_car >= 0) car_damage(G.target_car, 99999); run(0.2f, 0); break;
            case 11: G.robbed += s->value; run(0.1f, 0); break;
            }
            if(G.state == S_PLAY && G.step == step && guard > 2) { printf("  m%d step %d type %d stuck\n", mi + 1, step, s->type); }
        }
        if(G.state != S_PASSED) { printf("mission %d '%s': state %d step %d reason '%s'\n", mi + 1, G.m.title, G.state, G.step, G.fail_reason); fails++; }
    }
    printf("%d/%d missions passed, money %ld\n", mission_count() - fails, mission_count(), G.p.money);
    return fails != 0;
}
