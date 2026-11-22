// The story: the 46 missions from files/missions.bin, the same ones the Flipper version plays,
// with their briefings from files/briefings.txt.
#include "game.h"

extern const uint8_t asset_missions[];
extern const uint32_t asset_missions_size;
extern const uint8_t asset_briefings[];
extern const uint32_t asset_briefings_size;

enum {
    StepGoto,
    StepStealCar,
    StepLoseCops,
    StepGetWeapon,
    StepGetArmor,
    StepKill,
    StepDownHeli,
    StepDestroyTank,
    StepStealModel,
    StepSurvive,
    StepDestroyCar,
    StepRob,
};

#define REACH 55.0f
#define REACH_BOAT 140.0f
#define TARGET_SPAWN 520.0f
#define SHOP_SPRAY 2

// --- Loading -------------------------------------------------------------------------------------------------

int mission_count(void) {
    if(asset_missions_size < 5 || asset_missions[0] != 'G' || asset_missions[3] != 'Q') return 0;
    return asset_missions[4];
}

static const char* take_str(const uint8_t** p) {
    const char* s = (const char*)*p;
    while(**p) (*p)++;
    (*p)++;
    return s;
}

static uint16_t u16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

// Records point straight into the embedded file: strings stay where they are.
bool mission_load(int index, Mission* m) {
    if(index < 0 || index >= mission_count()) return false;
    const uint8_t* p = asset_missions + u16(asset_missions + 5 + 2 * index);
    mem_set(m, 0, sizeof(*m));
    m->title = take_str(&p);
    m->start = take_str(&p);
    m->steps = p[0];
    m->reward = u16(p + 1);
    m->cash = u16(p + 3);
    m->weapon = p[5];
    m->ammo = p[6];
    m->armor = p[7];
    p += 8;
    if(m->steps > MISSION_STEPS) m->steps = MISSION_STEPS;
    for(int i = 0; i < m->steps; i++) {
        Step* s = &m->step[i];
        s->type = *p++;
        s->place = take_str(&p);
        s->text = take_str(&p);
        s->time = u16(p);
        s->wanted = p[2];
        s->need_car = p[3];
        s->value = p[4];
        s->hint = p[5];
        s->vehicle = p[6];
        s->health = p[7];
        p += 8;
        if(!s->place[0]) s->place = NULL;
    }
    return true;
}

// Briefing pages: "@<n> title" starts a mission, "~" separates pages, '#' lines are comments.
// Copied into a buffer so each page is one string with its line breaks.
static char page_buf[512];

const char* briefing_page(int mission, int page, int* pages) {
    const char* s = (const char*)asset_briefings;
    const char* end = s + asset_briefings_size;
    int want = mission + 1, cur = -1, pg = 0, len = 0;
    *pages = 0;
    page_buf[0] = 0;
    while(s < end && *s) {
        const char* line = s;
        while(s < end && *s && *s != '\n') s++;
        int n = (int)(s - line);
        if(s < end && *s == '\n') s++;
        if(n && line[n - 1] == '\r') n--;
        if(n && line[0] == '#') continue;
        if(n && line[0] == '@') {
            if(cur == want) break;
            int v = 0;
            for(int i = 1; i < n && line[i] >= '0' && line[i] <= '9'; i++) v = v * 10 + line[i] - '0';
            cur = v;
            pg = 0;
            if(cur == want) *pages = 1;
            continue;
        }
        if(cur != want) continue;
        if(n == 1 && line[0] == '~') {
            pg++;
            *pages = pg + 1;
            continue;
        }
        if(pg != page) continue;
        // Flipper lines are short: join them into one paragraph for word wrapping.
        if(len && len < (int)sizeof(page_buf) - 2) page_buf[len++] = n ? ' ' : '\n';
        for(int i = 0; i < n && len < (int)sizeof(page_buf) - 1; i++) page_buf[len++] = line[i];
        page_buf[len] = 0;
    }
    return page_buf;
}

// --- Running a mission ---------------------------------------------------------------------------------------

static const Step* cur(void) {
    return &G.m.step[G.step];
}

static float dist2(float ax, float ay, float bx, float by) {
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

static int targets_spawned, robbed_base;
static bool wrong_vehicle_told;

// Puts a mission vehicle down near a place: boats on the nearest water, the rest on a road.
static int place_vehicle(uint8_t model, float x, float y, uint8_t driver) {
    bool boat = gtf_car_models[model].kind == GTF_KIND_BOAT;
    float vx, vy;
    if(!nearest_tile(x, y, boat ? 40 : 20, boat ? TM(T_WATER) : TM(T_STREET) | TM(T_ROAD), &vx, &vy)) {
        vx = x;
        vy = y;
    }
    int i = car_spawn(model, vx, vy, rngf() * 2 * PI, driver);
    if(i < 0) return -1;
    G.cars[i].mission = true;
    G.cars[i].parked = driver == DRIVER_NONE;
    return i;
}

static void begin_step(void) {
    const Step* s = cur();
    G.has_target = false;
    G.target_car = -1;
    // The PC city is six times the Flipper's (twice the detail, three times the size) and
    // everyone moves at half speed, so races get much more time.
    G.step_time = s->type == StepSurvive ? s->time : s->time * 9.0f;
    targets_spawned = 0;
    wrong_vehicle_told = false;
    if(s->wanted) set_wanted(s->wanted);
    if(s->place) G.has_target = place_xy(s->place, &G.tx, &G.ty);
    switch(s->type) {
    case StepStealCar:
        if(s->value) {
            // Something worth stealing, parked round the corner.
            uint8_t best = 0;
            for(int tries = 0; tries < 60; tries++) {
                uint8_t m = (uint8_t)(rng() % GTF_CAR_MODEL_COUNT);
                if(gtf_car_models[m].kind == GTF_KIND_CAR && gtf_car_models[m].rarity >= s->value) {
                    best = m;
                    break;
                }
            }
            float a = rngf() * 2 * PI;
            G.target_car = place_vehicle(best, G.p.x + m_cos(a) * 300, G.p.y + m_sin(a) * 300, DRIVER_NONE);
        }
        break;
    case StepGetWeapon:
        if(G.has_target) {
            // A gun waiting at the place.
            for(int i = 0; i < MAX_PICKUPS; i++) {
                Pickup* u = &G.pickups[i];
                if(u->active) continue;
                float x, y;
                if(!nearest_tile(G.tx, G.ty, 10, TM(T_FOOT) | TM(T_STREET), &x, &y)) break;
                u->active = true;
                u->type = PU_WEAPON;
                u->value = W_PISTOL;
                u->x = G.tx = x;
                u->y = G.ty = y;
                u->respawn = 0;
                break;
            }
        }
        break;
    case StepGetArmor:
        if(!G.has_target) {
            int i = nearest_pickup(PU_ARMOR, G.p.x, G.p.y);
            if(i >= 0) {
                G.tx = G.pickups[i].x;
                G.ty = G.pickups[i].y;
                G.has_target = true;
            }
        }
        break;
    case StepDownHeli:
        G.heli_down = false;
        if(G.p.wanted < 4) set_wanted(4);
        break;
    case StepDestroyTank: {
        G.tank_down = false;
        float a = rngf() * 2 * PI;
        int i = place_vehicle(GTF_MODEL_MAUERBRECHER, G.p.x + m_cos(a) * 450, G.p.y + m_sin(a) * 450, DRIVER_COP);
        if(i >= 0) {
            G.cars[i].tank = true;
            G.cars[i].health = 3200;
            G.cars[i].color = 0;
            G.target_car = i;
        }
        break;
    }
    case StepStealModel:
    case StepDestroyCar:
        if(G.has_target) G.target_car = place_vehicle(s->value, G.tx, G.ty, DRIVER_NONE);
        break;
    case StepRob:
        robbed_base = G.robbed;
        break;
    default:
        break;
    }
}

void story_start(int index) {
    if(!mission_load(index, &G.m)) return;
    G.mode = MODE_STORY;
    G.mission = index;
    G.page = 0;
    G.state = S_BRIEF;
}

// From the briefing into the city.
void story_continue(void) {
    float x = WORLD_W / 2.0f, y = WORLD_H / 2.0f;
    place_xy(G.m.start, &x, &y);
    world_reset(x, y);
    G.p.health = 100;
    G.p.armor = G.m.armor;
    if(G.m.cash) G.p.money += G.m.cash;
    // Flipper weapons count from "none"; ours from fists, which line up.
    if(G.m.weapon && G.m.weapon < W_COUNT) {
        G.p.weapon = G.m.weapon;
        int a = G.p.ammo[G.m.weapon] + (G.m.ammo ? G.m.ammo : 30);
        G.p.ammo[G.m.weapon] = (uint16_t)(a > 999 ? 999 : a);
    }
    G.step = 0;
    G.state = S_PLAY;
    begin_step();
}

static void fail(const char* why) {
    int n = 0;
    while(why[n] && n < 31) {
        G.fail_reason[n] = why[n];
        n++;
    }
    G.fail_reason[n] = 0;
    G.state = S_FAILED;
    set_wanted(0);
    audio_radio(-1);
    audio_engine(0);
}

static void next_step(void) {
    sfx_pickup();
    G.step++;
    if(G.step >= G.m.steps) {
        G.p.money += G.m.reward;
        if(G.mission + 1 > G.saved) G.saved = G.mission + 1;
        G.state = S_PASSED;
        set_wanted(0);
        audio_radio(-1);
        audio_engine(0);
        save_game();
        return;
    }
    begin_step();
}

static bool right_vehicle(const Step* s) {
    if(!s->need_car && !s->vehicle && !s->value && !s->health) return true;
    if(G.p.car < 0) return false;
    const Car* c = &G.cars[G.p.car];
    const GTFCarModel* m = &gtf_car_models[c->model];
    if(s->vehicle && m->kind != s->vehicle - 1) return false;
    if(s->type == StepGoto && s->value && m->rarity < s->value) return false;
    if(s->health && c->health < s->health * 10) return false;
    return true;
}

static const char* vehicle_hint(const Step* s) {
    if(s->vehicle == GTF_KIND_BOAT + 1) return "You need a boat";
    if(s->vehicle == GTF_KIND_BIKE + 1) return "You need a bike";
    if(s->health && G.p.car >= 0 && G.cars[G.p.car].health < s->health * 10) return "Too damaged! Get a better one";
    if(s->value && G.p.car >= 0) return "This car isn't fancy enough";
    return "You need a car";
}

void story_update(float dt) {
    if(G.mode != MODE_STORY || G.state != S_PLAY) return;
    const Step* s = cur();
    if(G.step_time > 0) {
        G.step_time -= dt;
        if(G.step_time <= 0) {
            G.step_time = 0;
            if(s->type == StepSurvive) {
                next_step();
                return;
            }
            fail("Out of time");
            return;
        }
    }
    // Mission vehicles that get wrecked before they're used.
    if(G.target_car >= 0) {
        Car* c = &G.cars[G.target_car];
        if(!c->active || (c->health <= 0 && c->fire <= 0)) {
            if(s->type == StepStealModel || (s->type == StepStealCar && G.p.car != G.target_car)) {
                if(s->type == StepStealModel) {
                    fail("The vehicle was wrecked");
                    return;
                }
                G.target_car = -1;
            }
        } else {
            G.tx = c->x;
            G.ty = c->y;
            G.has_target = true;
        }
    }
    float d2 = dist2(G.p.x, G.p.y, G.tx, G.ty);
    switch(s->type) {
    case StepGoto: {
        float r = (G.p.car >= 0 && car_is_boat(&G.cars[G.p.car])) ? REACH_BOAT : REACH;
        if(!G.has_target || d2 > r * r) {
            wrong_vehicle_told = false;
            break;
        }
        if(right_vehicle(s)) {
            next_step();
        } else if(!wrong_vehicle_told) {
            show_msg(vehicle_hint(s));
            wrong_vehicle_told = true;
        }
        break;
    }
    case StepStealCar:
        if(G.p.car >= 0 && !car_is_boat(&G.cars[G.p.car]) && gtf_car_models[G.cars[G.p.car].model].rarity >= s->value) next_step();
        break;
    case StepStealModel:
        if(G.p.car >= 0 && G.p.car == G.target_car) next_step();
        break;
    case StepLoseCops:
        if(s->hint == SHOP_SPRAY + 1 && G.p.wanted > 0) {
            float sx, sy;
            if(nearest_shop(SHOP_SPRAY, G.p.x, G.p.y, &sx, &sy) >= 0) {
                G.tx = sx;
                G.ty = sy;
                G.has_target = true;
            }
        }
        if(G.p.wanted == 0) next_step();
        break;
    case StepGetWeapon:
        for(int w = W_PISTOL; w < W_COUNT; w++) {
            if(G.p.ammo[w] > 0) {
                next_step();
                return;
            }
        }
        break;
    case StepGetArmor:
        if(G.p.armor > 0) next_step();
        break;
    case StepKill: {
        int want = s->value ? s->value : 1;
        if(!targets_spawned && G.has_target && d2 < TARGET_SPAWN * TARGET_SPAWN) {
            for(int k = 0; k < want; k++) {
                float x, y;
                if(!nearest_tile(G.tx + rng_range(-90, 90), G.ty + rng_range(-90, 90), 8, TM(T_FOOT) | TM(T_PARK), &x, &y)) continue;
                int i = ped_spawn(PED_TARGET, x, y);
                if(i >= 0) G.peds[i].health = 120;
            }
            targets_spawned = want;
            G.kills = 0;
        }
        if(targets_spawned) {
            // Follow the nearest target still standing.
            float best = 1e18f;
            bool alive = false;
            for(int i = 0; i < MAX_PEDS; i++) {
                Ped* p = &G.peds[i];
                if(!p->active || p->kind != PED_TARGET || p->health <= 0) continue;
                float d = dist2(p->x, p->y, G.p.x, G.p.y);
                alive = true;
                if(d < best) {
                    best = d;
                    G.tx = p->x;
                    G.ty = p->y;
                }
            }
            if(!alive || G.kills >= targets_spawned) next_step();
        }
        break;
    }
    case StepDownHeli:
        if(G.p.wanted < 4 && !G.heli_down) set_wanted(4);
        if(G.heli.active) {
            G.tx = G.heli.x;
            G.ty = G.heli.y;
            G.has_target = true;
        }
        if(G.heli_down) next_step();
        break;
    case StepDestroyTank:
        if(G.tank_down) next_step();
        break;
    case StepDestroyCar:
        if(G.target_car >= 0 && G.cars[G.target_car].health <= 0) next_step();
        break;
    case StepSurvive:
        G.has_target = false;
        if(G.p.wanted < s->wanted) set_wanted(s->wanted);
        break;
    case StepRob: {
        float sx, sy;
        if(nearest_shop(1, G.p.x, G.p.y, &sx, &sy) >= 0) {
            G.tx = sx;
            G.ty = sy;
            G.has_target = true;
        }
        if(G.robbed - robbed_base >= s->value) next_step();
        break;
    }
    default:
        next_step();
        break;
    }
}

void story_ped_killed(Ped* p) {
    if(G.mode == MODE_STORY && p->kind == PED_TARGET) G.kills++;
}

void story_car_destroyed(int car) {
    if(car == -2) {
        G.heli_down = true;
        show_msg("The chopper is down!");
        return;
    }
    if(car >= 0 && G.cars[car].tank) {
        G.tank_down = true;
        G.cars[car].tank = false;
    }
}

const char* story_objective(void) {
    if(G.mode != MODE_STORY || G.step >= G.m.steps) return NULL;
    return cur()->text;
}
