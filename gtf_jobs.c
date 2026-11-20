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
    static const char* const NAMES[JOB_COUNT] = {"", "Taxi driver", "Doener delivery", "Vigilante"};
    return NAMES[type];
}

const char* gtf_job_needs(JobType type) {
    static const char* const NEEDS[JOB_COUNT] = {
        "", "Needs a car. Drive fares around.", "Car or bike. Deliver from Imbiss.", "Needs a gun. Hunt criminals."};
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
    gtf_job_end(game, "");
    memset(&game->job, 0, sizeof(Job));
    game->job.type = type;
    game->keys_held = 0;
    game->ok_held = false;
    game->state = GameStatePlaying;
    if(type == JobTaxi) new_fare(game);
    if(type == JobDelivery) next_order(game);
    if(type == JobVigilante) new_criminal(game);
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
    default:
        break;
    }
}
