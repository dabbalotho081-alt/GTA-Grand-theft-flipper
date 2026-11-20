#include "gtf_jobs.h"
#include "gtf_shops.h"
#include "gtf_extras.h"
#include "gtf_property.h"

#define PICKUP_RADIUS 14
#define ARRIVE_RADIUS 28
#define STOPPED 1.2f
#define FARE_WAIT_TICKS (60 * TICKS_PER_SECOND)
#define CRIMINAL_TICKS (90 * TICKS_PER_SECOND)

static char msg[40];

const char* gtf_job_name(JobType type) {
    static const char* const NAMES[JOB_COUNT] = {
        "", "Taxi driver", "Doener delivery", "Vigilante", "Car export", "Street race", "Getaway driver",
        "Boat smuggling"};
    return NAMES[type];
}

const char* gtf_job_needs(JobType type) {
    static const char* const NEEDS[JOB_COUNT] = {
        "", "Car: drive fares around", "Car/bike: Imbiss orders", "Gun: hunt criminals", "Steal cars buyers want",
        "Car/bike: beat the clock", "Car: drive the crew", "Boat: pier to pier"};
    return NEEDS[type];
}

static uint8_t vehicle_kind(GTFGame* game) {
    Player* p = &game->player;
    return p->in_car ? gtf_car_models[game->cars[p->car_index].type].kind : 0xFF;
}

static int find_npc(GTFGame* game, NpcRole role) {
    for(int i = 0; i < MAX_NPCS; i++) {
        if(game->npcs[i].active && game->npcs[i].role == role) return i;
    }
    return -1;
}

static void clear_role(GTFGame* game, NpcRole role) {
    int i = find_npc(game, role);
    if(i >= 0) game->npcs[i].active = false;
}

void gtf_job_end(GTFGame* game, const char* reason) {
    static char summary[40];
    Job* j = &game->job;
    if(j->type == JobNone) return;
    clear_role(game, NpcRoleFare);
    clear_role(game, NpcRoleCriminal);
    char earned[16];
    gtf_format_money(earned, sizeof(earned), (uint32_t)(j->earned > 0 ? j->earned : 0));
    snprintf(summary, sizeof(summary), "%s Earned %s", reason, earned);
    gtf_show_message(game, summary);
    memset(j, 0, sizeof(Job));
}

static void new_fare(GTFGame* game) {
    Job* j = &game->job;
    int i = gtf_spawn_npc(game, game->player.x, game->player.y, 110, NpcRoleFare);
    if(i < 0) return;
    game->npcs[i].state = NpcWait;
    j->stage = 0;
    j->timer = FARE_WAIT_TICKS;
    gtf_show_message(game, "Pick up the fare");
}

// A landmark or district a decent drive away.
static bool pick_destination(GTFGame* game, float min_d, float max_d) {
    Job* j = &game->job;
    for(int attempt = 0; attempt < 80; attempt++) {
        bool landmark = gtf_rand_range(0, 1) == 0;
        const GTFPlace* places = landmark ? gtf_landmarks : gtf_districts;
        int n = landmark ? GTF_LANDMARK_COUNT : GTF_DISTRICT_COUNT;
        const GTFPlace* pl = &places[gtf_rand_range(0, n - 1)];
        float x = (float)(pl->tx * TILE_SIZE + TILE_SIZE / 2), y = (float)(pl->ty * TILE_SIZE + TILE_SIZE / 2);
        float d = gtf_dist_sq(x, y, game->player.x, game->player.y);
        if(d < min_d * min_d || d > max_d * max_d) continue;
        j->tx = x;
        j->ty = y;
        j->dest = pl->name;
        j->trip = fabsf(x - game->player.x) + fabsf(y - game->player.y);
        return true;
    }
    return false;
}

static int32_t trip_time(float trip, float speed) {
    return (int32_t)(trip / speed) + 15 * TICKS_PER_SECOND;
}

static void pay(GTFGame* game, int amount, const char* what) {
    Job* j = &game->job;
    j->level++;
    if(j->level % 5 == 0) amount += 500;
    game->player.money += amount;
    j->earned += amount;
    char cash[16];
    gtf_format_money(cash, sizeof(cash), (uint32_t)amount);
    snprintf(msg, sizeof(msg), "%s %s%s", what, cash, j->level % 5 == 0 ? " streak!" : "");
    gtf_show_message(game, msg);
    gtf_buzz(game, false);
}

static void next_order(GTFGame* game) {
    Job* j = &game->job;
    int shop = gtf_nearest_shop(ShopFood, game->player.x, game->player.y);
    j->stage = 0;
    j->tx = (float)(gtf_shops[shop].tx * TILE_SIZE + TILE_SIZE / 2);
    j->ty = (float)(gtf_shops[shop].ty * TILE_SIZE + TILE_SIZE / 2);
    j->dest = "Imbiss";
    j->timer = 0;
    gtf_show_message(game, "Pick up an order");
}

static bool pick_house(GTFGame* game) {
    Job* j = &game->job;
    for(int attempt = 0; attempt < 120; attempt++) {
        int h = gtf_rand_range(0, GTF_HOUSE_COUNT - 1);
        float x = (float)(gtf_houses[h].tx * TILE_SIZE + TILE_SIZE / 2);
        float y = (float)(gtf_houses[h].ty * TILE_SIZE + TILE_SIZE / 2);
        float d = gtf_dist_sq(x, y, game->player.x, game->player.y);
        if(d < 200.0f * 200.0f || d > 900.0f * 900.0f) continue;
        j->tx = x;
        j->ty = y;
        j->dest = gtf_districts[gtf_houses[h].district].name;
        j->trip = fabsf(x - game->player.x) + fabsf(y - game->player.y);
        return true;
    }
    return false;
}

static void new_criminal(GTFGame* game) {
    Job* j = &game->job;
    float x, y;
    // Spawn somewhere off to the side, then let them run.
    x = game->player.x + (float)gtf_rand_range(-150, 150);
    y = game->player.y + (float)gtf_rand_range(-90, 90);
    int i = gtf_spawn_npc(game, x, y, 60, NpcRoleCriminal);
    if(i < 0) return;
    game->npcs[i].hp = (uint8_t)(2 + j->level / 3);
    j->timer = CRIMINAL_TICKS;
    snprintf(msg, sizeof(msg), "Criminal #%d spotted!", j->level + 1);
    gtf_show_message(game, msg);
}

// --- Car export: steal what the buyer wants and deliver it in good shape. ---

static bool export_car_ok(GTFGame* game) {
    Player* p = &game->player;
    if(!p->in_car) return false;
    const GTFCarModel* m = &gtf_car_models[game->cars[p->car_index].type];
    return m->kind == GTF_KIND_CAR && m->rarity >= game->job.want_rarity;
}

static void export_order(GTFGame* game) {
    Job* j = &game->job;
    j->want_rarity = j->level < 2 ? 1 : (uint8_t)gtf_rand_range(1, j->level < 5 ? 2 : 3);
    if(!pick_destination(game, 300, 1400)) pick_destination(game, 100, 3000);
    j->stage = 0;
    j->timer = 240 * TICKS_PER_SECOND;
    snprintf(msg, sizeof(msg), "Wanted: %s+ car", gtf_rarity_names[j->want_rarity]);
    gtf_show_message(game, msg);
}

static void export_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    bool ok = export_car_ok(game);
    if(ok && j->stage == 0) {
        j->stage = 1;
        snprintf(msg, sizeof(msg), "Deliver it to %s", j->dest);
        gtf_show_message(game, msg);
    } else if(!ok && j->stage == 1) {
        j->stage = 0;
    }
    if(!ok || gtf_dist_sq(p->x, p->y, j->tx, j->ty) > ARRIVE_RADIUS * ARRIVE_RADIUS || p->car_speed >= STOPPED) return;
    const Car* car = &game->cars[p->car_index];
    int value = (int)(gtf_car_models[car->type].price / 8) * car->health / 100 + 100 * j->level;
    if(value < 300) value = 300;
    gtf_hand_over_car(game);
    pay(game, value, "Sold for");
    export_order(game);
}

static bool export_target(GTFGame* game, float* x, float* y) {
    Job* j = &game->job;
    if(j->stage == 1) {
        *x = j->tx;
        *y = j->ty;
        return true;
    }
    // Point at the nearest car on the street that would satisfy the buyer.
    int best = -1;
    float best_d = 0;
    for(int i = 0; i < MAX_CARS; i++) {
        const Car* c = &game->cars[i];
        const GTFCarModel* m = &gtf_car_models[c->type];
        if(!c->active || c->occupied || c->fire || m->kind != GTF_KIND_CAR || m->rarity < j->want_rarity) continue;
        float d = gtf_dist_sq(c->x, c->y, game->player.x, game->player.y);
        if(best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    if(best < 0) return false;
    *x = game->cars[best].x;
    *y = game->cars[best].y;
    return true;
}

// --- Street race: four checkpoints against the clock. ---

static void race_next(GTFGame* game) {
    Job* j = &game->job;
    if(!pick_destination(game, 150, 500)) pick_destination(game, 80, 1200);
    j->timer = (int32_t)(j->trip / 3.0f) + 6 * TICKS_PER_SECOND;
    snprintf(msg, sizeof(msg), "Checkpoint %d/%d", j->checkpoint + 1, j->checkpoints);
    gtf_show_message(game, msg);
}

static void race_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    uint8_t kind = vehicle_kind(game);
    if(kind != GTF_KIND_CAR && kind != GTF_KIND_BIKE) {
        gtf_job_end(game, "You left your ride.");
        return;
    }
    if(gtf_dist_sq(p->x, p->y, j->tx, j->ty) > ARRIVE_RADIUS * ARRIVE_RADIUS) return;
    if(++j->checkpoint < j->checkpoints) {
        race_next(game);
        return;
    }
    pay(game, 250 + j->level * 100 + (int)(j->timer / TICKS_PER_SECOND) * 5, "Race won!");
    j->checkpoint = 0;
    race_next(game);
}

// --- Getaway driver: collect the crew, lose the heat, drop them at the hideout. ---

static void getaway_job(GTFGame* game) {
    Job* j = &game->job;
    for(int attempt = 0; attempt < 120; attempt++) {
        int i = gtf_rand_range(0, GTF_SHOP_COUNT - 1);
        if(gtf_shops[i].type != ShopFood && gtf_shops[i].type != ShopGun) continue;
        float x = (float)(gtf_shops[i].tx * TILE_SIZE + TILE_SIZE / 2);
        float y = (float)(gtf_shops[i].ty * TILE_SIZE + TILE_SIZE / 2);
        float d = gtf_dist_sq(x, y, game->player.x, game->player.y);
        if(d < 250.0f * 250.0f || d > 1000.0f * 1000.0f) continue;
        j->tx = x;
        j->ty = y;
        break;
    }
    j->stage = 0;
    j->warned = false;
    j->timer = 120 * TICKS_PER_SECOND;
    gtf_show_message(game, "Pick up the crew");
}

static void getaway_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    if(vehicle_kind(game) != GTF_KIND_CAR) {
        gtf_job_end(game, "The crew bailed.");
        return;
    }
    if(gtf_dist_sq(p->x, p->y, j->tx, j->ty) > ARRIVE_RADIUS * ARRIVE_RADIUS) return;
    if(j->stage == 0) {
        if(p->car_speed >= STOPPED) return;
        if(p->wanted_level < 3) gtf_set_wanted(game, 3);
        if(!pick_house(game)) return;
        j->stage = 1;
        j->timer = 240 * TICKS_PER_SECOND;
        gtf_show_message(game, "Go! Lose the cops!");
        gtf_buzz(game, true);
        return;
    }
    if(p->wanted_level > 0) {
        if(!j->warned) gtf_show_message(game, "Lose the cops first!");
        j->warned = true;
        return;
    }
    pay(game, 900 + j->level * 250, "Clean getaway!");
    getaway_job(game);
}

// --- Boat smuggling: crates from pier to pier on the same stretch of water. ---

static int nearest_pier(float x, float y) {
    int best = 0;
    float best_d = 0;
    for(int i = 0; i < GTF_PIER_COUNT; i++) {
        float d = gtf_dist_sq(x, y, gtf_piers[i].tx * TILE_SIZE, gtf_piers[i].ty * TILE_SIZE);
        if(i == 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

static void pier_target(GTFGame* game, int i) {
    Job* j = &game->job;
    j->tx = (float)(gtf_piers[i].tx * TILE_SIZE + TILE_SIZE / 2);
    j->ty = (float)(gtf_piers[i].ty * TILE_SIZE + TILE_SIZE / 2);
    j->dest = gtf_piers[i].name;
}

static void smuggle_next(GTFGame* game) {
    Job* j = &game->job;
    int pick = -1, far = -1;
    float far_d = 0;
    for(int attempt = 0; attempt < GTF_PIER_COUNT * 3; attempt++) {
        int i = gtf_rand_range(0, GTF_PIER_COUNT - 1);
        if(gtf_piers[i].water != j->water) continue;
        float d = gtf_dist_sq(gtf_piers[i].tx * TILE_SIZE, gtf_piers[i].ty * TILE_SIZE, game->player.x, game->player.y);
        if(d > far_d) {
            far = i;
            far_d = d;
        }
        if(d >= 300.0f * 300.0f && d <= 2000.0f * 2000.0f) {
            pick = i;
            break;
        }
    }
    if(pick < 0) pick = far >= 0 ? far : nearest_pier(game->player.x, game->player.y);
    pier_target(game, pick);
    j->trip = fabsf(j->tx - game->player.x) + fabsf(j->ty - game->player.y);
    j->stage = 1;
    j->timer = (int32_t)(j->trip / 1.4f) + 20 * TICKS_PER_SECOND;
    if(game->player.wanted_level < 2) gtf_set_wanted(game, 2);
    snprintf(msg, sizeof(msg), "Crate to %s", j->dest);
    gtf_show_message(game, msg);
}

static void smuggle_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    if(vehicle_kind(game) != GTF_KIND_BOAT) {
        gtf_job_end(game, "You left the boat.");
        return;
    }
    if(gtf_dist_sq(p->x, p->y, j->tx, j->ty) > ARRIVE_RADIUS * ARRIVE_RADIUS) return;
    if(j->stage == 1) pay(game, 400 + (int)(j->trip / 6) + (int)(j->timer / TICKS_PER_SECOND) * 3, "Crate paid");
    smuggle_next(game);
}

void gtf_job_start(GTFGame* game, JobType type) {
    uint8_t kind = vehicle_kind(game);
    game->jobs_note = NULL;
    if(game->mode != ModeClassic) {
        game->jobs_note = "Classic mode only";
        return;
    }
    if(type == JobTaxi && kind != GTF_KIND_CAR) {
        game->jobs_note = "Get in a car first";
        return;
    }
    if(type == JobDelivery && kind != GTF_KIND_CAR && kind != GTF_KIND_BIKE) {
        game->jobs_note = "Get a car or bike first";
        return;
    }
    if(type == JobVigilante && !gtf_armed(&game->player)) {
        game->jobs_note = "You need a gun";
        return;
    }
    if(type == JobRace && kind != GTF_KIND_CAR && kind != GTF_KIND_BIKE) {
        game->jobs_note = "Get a car or bike first";
        return;
    }
    if(type == JobGetaway && kind != GTF_KIND_CAR) {
        game->jobs_note = "Get in a car first";
        return;
    }
    if(type == JobSmuggle && kind != GTF_KIND_BOAT) {
        game->jobs_note = "Get in a boat first";
        return;
    }
    gtf_job_end(game, "");
    memset(&game->job, 0, sizeof(Job));
    game->job.type = type;
    game->keys_held = 0;
    game->ok_held = false;
    game->state = GameStatePlaying;
    if(type == JobTaxi) new_fare(game);
    if(type == JobDelivery) next_order(game);
    if(type == JobVigilante) new_criminal(game);
    if(type == JobExport) export_order(game);
    if(type == JobRace) {
        game->job.checkpoints = 4;
        race_next(game);
    }
    if(type == JobGetaway) getaway_job(game);
    if(type == JobSmuggle) {
        int start = nearest_pier(game->player.x, game->player.y);
        game->job.water = gtf_piers[start].water;
        pier_target(game, start);
        game->job.stage = 0;
        game->job.timer = 120 * TICKS_PER_SECOND;
        snprintf(msg, sizeof(msg), "Pick up at %s", game->job.dest);
        gtf_show_message(game, msg);
    }
}

void gtf_job_npc_killed(GTFGame* game, NpcRole role) {
    Job* j = &game->job;
    if(role == NpcRoleFare && j->type == JobTaxi) {
        gtf_job_end(game, "You hurt the fare!");
        return;
    }
    if(role == NpcRoleCriminal && j->type == JobVigilante) {
        game->stats.criminals_caught++;
        pay(game, 150 + j->level * 100, "Justice!");
        new_criminal(game);
    }
}

bool gtf_job_target(GTFGame* game, float* x, float* y) {
    Job* j = &game->job;
    if(j->type == JobNone || !game->has_game) return false;
    if(j->type == JobExport) return export_target(game, x, y);
    NpcRole role = j->type == JobVigilante ? NpcRoleCriminal : (j->type == JobTaxi && j->stage == 0) ? NpcRoleFare : NpcRolePed;
    if(role != NpcRolePed) {
        int i = find_npc(game, role);
        if(i < 0) return false;
        *x = game->npcs[i].x;
        *y = game->npcs[i].y;
        return true;
    }
    *x = j->tx;
    *y = j->ty;
    return true;
}

static void taxi_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    if(vehicle_kind(game) != GTF_KIND_CAR) {
        gtf_job_end(game, "You left the cab.");
        return;
    }
    if(j->stage == 0) {
        int i = find_npc(game, NpcRoleFare);
        if(i < 0) {
            new_fare(game);
            return;
        }
        NPC* fare = &game->npcs[i];
        if(gtf_dist_sq(p->x, p->y, fare->x, fare->y) < PICKUP_RADIUS * PICKUP_RADIUS && p->car_speed < STOPPED) {
            fare->active = false;
            if(!pick_destination(game, 300, 1400)) pick_destination(game, 100, 3000);
            j->stage = 1;
            j->timer = trip_time(j->trip, 2.0f);
            snprintf(msg, sizeof(msg), "To %s!", j->dest);
            gtf_show_message(game, msg);
        }
        return;
    }
    if(gtf_dist_sq(p->x, p->y, j->tx, j->ty) < ARRIVE_RADIUS * ARRIVE_RADIUS && p->car_speed < STOPPED) {
        int bonus = (int)(j->timer / TICKS_PER_SECOND) * 2;
        game->stats.taxi_fares++;
        pay(game, 40 + (int)(j->trip / 20) + bonus, "Fare");
        new_fare(game);
    }
}

static void delivery_tick(GTFGame* game) {
    Job* j = &game->job;
    Player* p = &game->player;
    uint8_t kind = vehicle_kind(game);
    if(kind != GTF_KIND_CAR && kind != GTF_KIND_BIKE) {
        gtf_job_end(game, "You left your ride.");
        return;
    }
    if(gtf_dist_sq(p->x, p->y, j->tx, j->ty) > ARRIVE_RADIUS * ARRIVE_RADIUS) return;
    if(j->stage == 0) {
        if(!pick_house(game)) return;
        j->stage = 1;
        j->timer = trip_time(j->trip, 1.8f);
        snprintf(msg, sizeof(msg), "Deliver to %s", j->dest);
        gtf_show_message(game, msg);
        return;
    }
    int bonus = (int)(j->timer / TICKS_PER_SECOND) * 3;
    game->stats.deliveries++;
    pay(game, 60 + (int)(j->trip / 25) + bonus, "Tip");
    next_order(game);
}

static void vigilante_tick(GTFGame* game) {
    Job* j = &game->job;
    int i = find_npc(game, NpcRoleCriminal);
    if(i < 0) {
        new_criminal(game);
        return;
    }
    NPC* c = &game->npcs[i];
    Player* p = &game->player;
    // From the fourth criminal on, they shoot back.
    if(j->level >= 3 && ++c->fire_timer >= 40) {
        c->fire_timer = 0;
        if(gtf_dist_sq(c->x, c->y, p->x, p->y) < 70 * 70) gtf_enemy_shot(game, c->x, c->y);
    }
}

void gtf_job_tick(GTFGame* game) {
    Job* j = &game->job;
    if(j->type == JobNone) return;
    if(j->timer > 0 && --j->timer == 0) {
        gtf_job_end(game, "Out of time!");
        return;
    }
    switch(j->type) {
    case JobTaxi:
        taxi_tick(game);
        break;
    case JobDelivery:
        delivery_tick(game);
        break;
    case JobVigilante:
        vigilante_tick(game);
        break;
    case JobExport:
        export_tick(game);
        break;
    case JobRace:
        race_tick(game);
        break;
    case JobGetaway:
        getaway_tick(game);
        break;
    case JobSmuggle:
        smuggle_tick(game);
        break;
    default:
        break;
    }
}
