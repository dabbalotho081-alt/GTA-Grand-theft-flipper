#include "gtf.h"
#include "gtf_map.h"
#include "gtf_story.h"
#include "gtf_music.h"
#include "gtf_shops.h"
#include "gtf_property.h"
#include "gtf_jobs.h"
#include "gtf_extras.h"
#include "gtf_loading.h"
#include "gtf_rampage.h"
#include "gtf_awards.h"
#include "gtf_ubahn.h"
#include "gtf_bribe.h"

static uint32_t rand_seed = 42;

static uint32_t gtf_rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed >> 16) & 0x7FFF;
}

static int rand_range(int lo, int hi) {
    return lo + (int)(gtf_rand() % (uint32_t)(hi - lo + 1));
}

int gtf_rand_range(int lo, int hi) {
    return rand_range(lo, hi);
}

static const int DIR_DX[] = {0, 0, -1, 1};
static const int DIR_DY[] = {-1, 1, 0, 0};

static Direction opposite(Direction d) {
    static const Direction opp[] = {DirDown, DirUp, DirRight, DirLeft};
    return opp[d];
}

static Direction dir_toward(float dx, float dy) {
    if(fabsf(dx) > fabsf(dy)) return dx > 0 ? DirRight : DirLeft;
    return dy > 0 ? DirDown : DirUp;
}

static bool is_car_lane(TileType t) {
    return t == TileRoad || t == TileStreet;
}

static bool is_ped_area(TileType t) {
    return t == TileFoot || t == TilePark;
}

static bool walkable(TileType t) {
    return gtf_tile_walkable(t);
}

static bool driveable(TileType t) {
    return gtf_tile_driveable(t);
}

static bool is_water(TileType t) {
    return t == TileWater;
}

// Motorbikes also cut through parks.
static bool bike_ok(TileType t) {
    return gtf_tile_driveable(t) || t == TilePark;
}

static bool is_curb(TileType t) {
    return t == TileFoot || t == TileStreet;
}

typedef bool (*TileRule)(TileType);

static TileRule vehicle_rule(uint8_t kind) {
    return kind == GTF_KIND_BOAT ? is_water : kind == GTF_KIND_BIKE ? bike_ok : driveable;
}

bool gtf_vehicle_can_enter(uint8_t kind, TileType t) {
    return vehicle_rule(kind)(t);
}

static uint8_t kind_of(const Car* car) {
    return gtf_car_models[car->type].kind;
}

float gtf_dist_sq(float ax, float ay, float bx, float by) {
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

// Octagonal length estimate (within about 8%); the firmware does not export sqrtf.
static float approx_len(float dx, float dy) {
    float ax = fabsf(dx), ay = fabsf(dy);
    float mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    return mx + 0.41f * mn;
}

static void aim(float dx, float dy, float speed, float* vx, float* vy) {
    float len = approx_len(dx, dy);
    if(len < 1) len = 1;
    *vx = dx / len * speed;
    *vy = dy / len * speed;
}

static bool line_of_sight(float x0, float y0, float x1, float y1) {
    int steps = (int)(approx_len(x1 - x0, y1 - y0) / 4);
    for(int i = 1; i < steps; i++) {
        float t = (float)i / (float)steps;
        if(gtf_tile_at(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t) == TileBuilding) return false;
    }
    return true;
}

static void spawn_particle(GTFGame* game, ParticleType type, float x, float y, float vx, float vy, uint8_t ttl) {
    Particle* slot = &game->particles[0];
    for(int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &game->particles[i];
        if(p->ttl == 0) {
            slot = p;
            break;
        }
        // Reuse the shortest-lived particle when all slots are busy.
        if(p->ttl < slot->ttl) slot = p;
    }
    slot->type = type;
    slot->x = x;
    slot->y = y;
    slot->vx = vx;
    slot->vy = vy;
    slot->ttl = ttl;
}

static void spawn_sparks(GTFGame* game, float x, float y) {
    for(int i = 0; i < 4; i++) {
        spawn_particle(
            game, ParticleSpark, x, y, (float)rand_range(-10, 10) / 10.0f,
            (float)rand_range(-10, 10) / 10.0f, (uint8_t)rand_range(4, 8));
    }
}

static void update_particles(GTFGame* game) {
    for(int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &game->particles[i];
        if(p->ttl == 0) continue;
        p->ttl--;
        p->x += p->vx;
        p->y += p->vy;
    }
}

static void spawn_bullet(
    GTFGame* game,
    float x,
    float y,
    float vx,
    float vy,
    bool from_player,
    BulletKind kind,
    uint8_t ttl,
    uint8_t damage) {
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(b->active) continue;
        b->active = true;
        b->x = x;
        b->y = y;
        b->vx = vx;
        b->vy = vy;
        b->from_player = from_player;
        b->kind = kind;
        b->ttl = ttl;
        b->damage = damage;
        return;
    }
}

static void bump_wanted(GTFGame* game, int amount) {
    game->player.wanted_level += amount;
    if(game->player.wanted_level > 5) game->player.wanted_level = 5;
    game->player.wanted_timer = WANTED_DECAY_TICKS;
}

void gtf_set_wanted(GTFGame* game, int level) {
    game->player.wanted_level = level;
    game->player.wanted_timer = WANTED_DECAY_TICKS;
}

void gtf_show_message(GTFGame* game, const char* text) {
    game->message = text;
    game->message_timer = 4 * TICKS_PER_SECOND;
}

// Finds a random tile center near (cx, cy) whose tile satisfies ok(), optionally off-screen.
static bool find_spot(
    float cx,
    float cy,
    int radius,
    bool offscreen,
    bool (*ok)(TileType),
    float* ox,
    float* oy) {
    for(int i = 0; i < 60; i++) {
        int dx = rand_range(-radius, radius);
        int dy = rand_range(-radius, radius);
        if(offscreen && abs(dx) < SCREEN_W / 2 + 8 && abs(dy) < SCREEN_H / 2 + 8) continue;
        int tx = ((int)cx + dx) / TILE_SIZE;
        int ty = ((int)cy + dy) / TILE_SIZE;
        if((int)cx + dx < 0 || (int)cy + dy < 0) continue;
        if(ok(gtf_get_tile(tx, ty))) {
            *ox = (float)(tx * TILE_SIZE + TILE_SIZE / 2);
            *oy = (float)(ty * TILE_SIZE + TILE_SIZE / 2);
            return true;
        }
    }
    return false;
}

// Moves (x, y) by speed in dir if the destination is allowed; slides toward an open lane
// when the move is blocked so turning into side streets does not need pixel precision.
static bool try_move(float* x, float* y, Direction dir, float speed, bool (*ok)(TileType)) {
    float nx = *x + DIR_DX[dir] * speed;
    float ny = *y + DIR_DY[dir] * speed;
    if(ok(gtf_tile_at(nx, ny))) {
        *x = nx;
        *y = ny;
        return true;
    }
    for(int side = -1; side <= 1; side += 2) {
        float sx = *x + (DIR_DX[dir] == 0 ? side * 4 : 0);
        float sy = *y + (DIR_DY[dir] == 0 ? side * 4 : 0);
        if(ok(gtf_tile_at(sx + DIR_DX[dir] * speed, sy + DIR_DY[dir] * speed)) &&
           ok(gtf_tile_at(sx, sy))) {
            if(DIR_DX[dir] == 0) *x += side;
            if(DIR_DY[dir] == 0) *y += side;
            return false;
        }
    }
    return false;
}

// Greedy pursuit along the street grid; wanders for a moment when boxed in.
static void chase(
    float* x,
    float* y,
    Direction* dir,
    int* stuck,
    float tx,
    float ty,
    float speed,
    bool (*ok)(TileType)) {
    float dx = tx - *x, dy = ty - *y;
    if(*stuck > 0) {
        (*stuck)--;
        if(!try_move(x, y, *dir, speed, ok)) *dir = (Direction)rand_range(0, 3);
        return;
    }
    Direction primary = dir_toward(dx, dy);
    Direction secondary = fabsf(dx) > fabsf(dy) ? (dy > 0 ? DirDown : DirUp) : (dx > 0 ? DirRight : DirLeft);
    if(try_move(x, y, primary, speed, ok)) {
        *dir = primary;
    } else if(try_move(x, y, secondary, speed, ok)) {
        *dir = secondary;
    } else {
        *dir = (Direction)rand_range(0, 3);
        *stuck = rand_range(10, 30);
    }
}

// Traffic picks models by spawn weight, so the best vehicles are the rarest.
static uint8_t random_model(bool boat) {
    static uint32_t totals[2];
    uint32_t* total = &totals[boat ? 1 : 0];
    if(!*total) {
        for(int i = 0; i < GTF_CAR_TYPES; i++) {
            if((gtf_car_models[i].kind == GTF_KIND_BOAT) == boat) *total += gtf_car_models[i].weight;
        }
    }
    uint32_t r = ((gtf_rand() << 15) | gtf_rand()) % *total;
    for(int i = 0; i < GTF_CAR_TYPES; i++) {
        if((gtf_car_models[i].kind == GTF_KIND_BOAT) != boat) continue;
        if(r < gtf_car_models[i].weight) return (uint8_t)i;
        r -= gtf_car_models[i].weight;
    }
    return 0;
}

static void place_car(GTFGame* game, Car* car, bool offscreen) {
    float x, y;
    // Now and then a boat, when there is water nearby.
    bool boat = rand_range(0, 3) == 0 &&
                find_spot(game->player.x, game->player.y, 160, offscreen, is_water, &x, &y);
    if(!boat && !find_spot(game->player.x, game->player.y, 160, offscreen, is_car_lane, &x, &y)) {
        car->active = false;
        return;
    }
    memset(car, 0, sizeof(Car));
    car->x = x;
    car->y = y;
    car->active = true;
    car->speed = boat ? 1.0f : (float)rand_range(1, 2);
    car->dir = (Direction)rand_range(0, 3);
    car->type = random_model(boat);
    car->health = 100;
}

static void place_npc(GTFGame* game, NPC* npc, bool offscreen) {
    float x, y;
    memset(npc, 0, sizeof(NPC));
    if(!find_spot(game->player.x, game->player.y, 140, offscreen, is_ped_area, &x, &y)) return;
    npc->x = x;
    npc->y = y;
    npc->active = true;
    npc->hp = 2;
    npc->dir = (Direction)rand_range(0, 3);
    npc->walk_timer = rand_range(30, 90);
}

int gtf_spawn_npc(GTFGame* game, float x, float y, int radius, NpcRole role) {
    float sx, sy;
    if(role == NpcRoleFare) {
        // Fares wait at the curb, ahead of the player.
        if(!find_spot(x, y, radius, true, is_curb, &sx, &sy)) return -1;
    } else if(!find_spot(x, y, radius, false, is_ped_area, &sx, &sy) &&
              !find_spot(x, y, radius, false, walkable, &sx, &sy)) {
        return -1;
    }
    NPC* npc = &game->npcs[0];
    memset(npc, 0, sizeof(NPC));
    npc->x = sx;
    npc->y = sy;
    npc->active = true;
    npc->role = role;
    npc->hp = 3;
    npc->walk_timer = 40;
    return 0;
}

int gtf_spawn_target(GTFGame* game, float x, float y) {
    return gtf_spawn_npc(game, x, y, 40, NpcRoleTarget);
}

void gtf_place_xy(const char* name, float* x, float* y) {
    for(int i = 0; i < GTF_LANDMARK_COUNT; i++) {
        if(strcmp(gtf_landmarks[i].name, name) == 0) {
            *x = (float)(gtf_landmarks[i].tx * TILE_SIZE + TILE_SIZE / 2);
            *y = (float)(gtf_landmarks[i].ty * TILE_SIZE + TILE_SIZE / 2);
            return;
        }
    }
    for(int i = 0; i < GTF_DISTRICT_COUNT; i++) {
        if(strcmp(gtf_districts[i].name, name) == 0) {
            *x = (float)(gtf_districts[i].tx * TILE_SIZE + TILE_SIZE / 2);
            *y = (float)(gtf_districts[i].ty * TILE_SIZE + TILE_SIZE / 2);
            return;
        }
    }
    *x = (float)(GTF_START_TX * TILE_SIZE + TILE_SIZE / 2);
    *y = (float)(GTF_START_TY * TILE_SIZE + TILE_SIZE / 2);
}

void gtf_game_init(GTFGame* game) {
    FuriMutex* mutex = game->mutex;
    memset(game, 0, sizeof(GTFGame));
    game->mutex = mutex;
    game->running = true;
    game->state = GameStateLoading;
    game->rampage.active = -1;
    game->ubahn_inside = -1;
    game->tip = (uint8_t)(furi_get_tick() % 251);
    game->weather_timer = 60 * TICKS_PER_SECOND;
}

void gtf_reset_world(GTFGame* game, float x, float y) {
    memset(&game->player, 0, sizeof(Player));
    memset(game->cars, 0, sizeof(game->cars));
    memset(game->npcs, 0, sizeof(game->npcs));
    memset(game->cops, 0, sizeof(game->cops));
    memset(&game->heli, 0, sizeof(Heli));
    memset(&game->tank, 0, sizeof(Tank));
    memset(game->bullets, 0, sizeof(game->bullets));
    memset(game->particles, 0, sizeof(game->particles));
    memset(game->weapon_timer, 0, sizeof(game->weapon_timer));
    memset(&game->job, 0, sizeof(Job));
    gtf_rampage_cancel(game);
    game->rampage.cooldown = 0;
    game->shake = 0;
    game->message = NULL;
    game->message_timer = 0;

    rand_seed = furi_get_tick() ^ 0xDEADBEEF;

    // Start on the nearest open tile to the requested spot.
    gtf_map_focus(x, y);
    int cx = (int)x / TILE_SIZE, cy = (int)y / TILE_SIZE;
    for(int r = 0; r < 24; r++) {
        bool found = false;
        for(int dy = -r; dy <= r && !found; dy++) {
            for(int dx = -r; dx <= r && !found; dx++) {
                if(abs(dx) != r && abs(dy) != r) continue;
                TileType t = gtf_get_tile(cx + dx, cy + dy);
                if(t == TileFoot || t == TileStreet || t == TileRoad) {
                    x = (float)((cx + dx) * TILE_SIZE + TILE_SIZE / 2);
                    y = (float)((cy + dy) * TILE_SIZE + TILE_SIZE / 2);
                    found = true;
                }
            }
        }
        if(found) break;
    }

    Player* p = &game->player;
    p->x = x;
    p->y = y;
    p->dir = DirDown;
    p->car_index = -1;
    p->health = 100;
    gtf_map_focus(p->x, p->y);

    for(int i = 0; i < MAX_CARS; i++) place_car(game, &game->cars[i], false);
    for(int i = 0; i < MAX_NPCS; i++) place_npc(game, &game->npcs[i], false);

    game->keys_held = 0;
    game->ok_held = false;
    game->shop_inside = -1;
    game->house_inside = -1;
    game->area_name = NULL;
    game->cam_fx = p->x - SCREEN_W / 2;
    game->cam_fy = p->y - SCREEN_H / 2;
    game->camera_x = (int)game->cam_fx;
    game->camera_y = (int)game->cam_fy;
    game->has_game = true;
    gtf_ubahn_settle(game);
}

static void new_classic_game(GTFGame* game) {
    game->mode = ModeClassic;
    if(!gtf_classic_load(game)) {
        gtf_reset_world(
            game, (float)(GTF_START_TX * TILE_SIZE + TILE_SIZE / 2),
            (float)(GTF_START_TY * TILE_SIZE + TILE_SIZE / 2));
    }
    game->state = GameStatePlaying;
}

static void update_camera(GTFGame* game) {
    float target_x = game->player.x - SCREEN_W / 2;
    float target_y = game->player.y - SCREEN_H / 2;
    if(game->player.in_car) {
        // Look ahead in the driving direction.
        target_x += DIR_DX[game->player.dir] * game->player.car_speed * 8;
        target_y += DIR_DY[game->player.dir] * game->player.car_speed * 4;
    }

    game->cam_fx += (target_x - game->cam_fx) * 0.25f;
    game->cam_fy += (target_y - game->cam_fy) * 0.25f;

    if(game->cam_fx < 0) game->cam_fx = 0;
    if(game->cam_fy < 0) game->cam_fy = 0;
    if(game->cam_fx > MAP_W - SCREEN_W) game->cam_fx = MAP_W - SCREEN_W;
    if(game->cam_fy > MAP_H - SCREEN_H) game->cam_fy = MAP_H - SCREEN_H;

    game->camera_x = (int)(game->cam_fx + 0.5f);
    game->camera_y = (int)(game->cam_fy + 0.5f);
    if(game->shake > 0) {
        game->shake--;
        game->camera_x += rand_range(-1, 1);
        game->camera_y += rand_range(-1, 1);
    }
}

static bool check_collision(float x1, float y1, float w1, float h1, float x2, float y2, float w2, float h2) {
    return x1 < x2 + w2 && x1 + w1 > x2 && y1 < y2 + h2 && y1 + h1 > y2;
}

// --- Pedestrians ---------------------------------------------------------

static void scare(GTFGame* game, NPC* npc, int ticks) {
    npc->state = NpcFlee;
    npc->threat_x = game->player.x;
    npc->threat_y = game->player.y;
    if(npc->flee_timer < ticks) npc->flee_timer = ticks;
}

// Everyone who sees (or, without need_sight, hears) something at (x, y) runs from the player.
static void alarm(GTFGame* game, float x, float y, int radius, bool need_sight) {
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(!npc->active) continue;
        if(gtf_dist_sq(npc->x, npc->y, x, y) > (float)(radius * radius)) continue;
        if(need_sight && !line_of_sight(npc->x, npc->y, x, y)) continue;
        scare(game, npc, 150);
    }
}

static void kill_npc(GTFGame* game, NPC* npc, int money) {
    spawn_particle(game, ParticleSplat, npc->x, npc->y, 0, 0, 150);
    npc->active = false;
    game->player.money += money;
    game->stats.people_wasted++;
    gtf_rampage_kill(game);
    NpcRole role = npc->role;
    npc->role = NpcRolePed;
    if(role == NpcRoleCriminal) {
        // Vigilante work: no stars for taking out a wanted criminal.
        gtf_job_npc_killed(game, role);
        return;
    }
    bump_wanted(game, 1);
    alarm(game, npc->x, npc->y, 70, true);
    if(role == NpcRoleTarget) gtf_story_target_killed(game);
    if(role == NpcRoleFare) gtf_job_npc_killed(game, role);
}

static void hurt_npc(GTFGame* game, NPC* npc, int damage, int money) {
    if(npc->hp <= damage) {
        kill_npc(game, npc, money);
        return;
    }
    npc->hp -= damage;
    spawn_particle(game, ParticleSplat, npc->x, npc->y, 0, 0, 30);
    scare(game, npc, 400);
    alarm(game, npc->x, npc->y, 70, true);
}

static void update_npcs(GTFGame* game) {
    Player* p = &game->player;
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(!npc->active) {
            if(game->tick % 20 == 0) place_npc(game, npc, true);
            continue;
        }

        float d2 = gtf_dist_sq(npc->x, npc->y, p->x, p->y);
        if(npc->state == NpcWait) continue;
        if(!p->in_car && gtf_armed(p) && d2 < 40 * 40 && line_of_sight(npc->x, npc->y, p->x, p->y)) {
            scare(game, npc, 120);
        }
        if(p->in_car && p->car_speed > 2.0f && d2 < 20 * 20) scare(game, npc, 40);

        if(npc->state == NpcFlee) {
            if(d2 < 90 * 90) {
                npc->threat_x = p->x;
                npc->threat_y = p->y;
            }
            float speed = npc->hp < 2 ? 0.9f : NPC_FLEE_SPEED;
            Direction away = dir_toward(npc->x - npc->threat_x, npc->y - npc->threat_y);
            if(try_move(&npc->x, &npc->y, away, speed, walkable)) {
                npc->dir = away;
            } else {
                Direction side = (away == DirUp || away == DirDown) ? (rand_range(0, 1) ? DirLeft : DirRight) :
                                                                      (rand_range(0, 1) ? DirUp : DirDown);
                if(try_move(&npc->x, &npc->y, side, speed, walkable)) npc->dir = side;
            }
            if(--npc->flee_timer <= 0) npc->state = NpcWalk;
        } else {
            if(--npc->walk_timer <= 0) {
                npc->dir = (Direction)rand_range(0, 3);
                npc->walk_timer = rand_range(30, 110);
            }
            float nx = npc->x + DIR_DX[npc->dir] * NPC_SPEED;
            float ny = npc->y + DIR_DY[npc->dir] * NPC_SPEED;
            if(is_ped_area(gtf_tile_at(nx, ny))) {
                npc->x = nx;
                npc->y = ny;
            } else {
                npc->dir = (Direction)rand_range(0, 3);
            }
        }

        if(npc->role == NpcRolePed && d2 > DESPAWN_DISTANCE * DESPAWN_DISTANCE) place_npc(game, npc, true);
    }
}

// --- Traffic --------------------------------------------------------------

static void steer_ai_car(Car* car) {
    int px = (int)car->x, py = (int)car->y;
    bool at_center = (px % TILE_SIZE == TILE_SIZE / 2) && (py % TILE_SIZE == TILE_SIZE / 2);
    if(!at_center) return;

    int tx = px / TILE_SIZE, ty = py / TILE_SIZE;
    Direction options[4];
    int n = 0;
    for(int d = 0; d < 4; d++) {
        if((Direction)d == opposite(car->dir)) continue;
        if(is_car_lane(gtf_get_tile(tx + DIR_DX[d], ty + DIR_DY[d]))) options[n++] = (Direction)d;
    }
    bool ahead_open = is_car_lane(gtf_get_tile(tx + DIR_DX[car->dir], ty + DIR_DY[car->dir]));
    if(n == 0) {
        car->dir = opposite(car->dir);
    } else if(!ahead_open || rand_range(0, 5) == 0) {
        car->dir = options[rand_range(0, n - 1)];
    }
}

static void update_car_ai(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active) {
            if(game->tick % 20 == 0) place_car(game, car, true);
            continue;
        }
        if(car->occupied || car->fire) continue;
        if(car->bump) {
            car->bump--;
            continue;
        }
        if(kind_of(car) == GTF_KIND_BOAT) {
            float nx = car->x + DIR_DX[car->dir] * car->speed;
            float ny = car->y + DIR_DY[car->dir] * car->speed;
            if(is_water(gtf_tile_at(nx, ny)) && rand_range(0, 80) != 0) {
                car->x = nx;
                car->y = ny;
            } else {
                car->dir = (Direction)rand_range(0, 3);
            }
            if(car->speed > 0 && game->tick % 6 == 0) {
                spawn_particle(game, ParticleWake, car->x - DIR_DX[car->dir] * 6, car->y - DIR_DY[car->dir] * 6, 0, 0, 12);
            }
            if(!car->reserved && gtf_dist_sq(car->x, car->y, game->player.x, game->player.y) > DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
                place_car(game, car, true);
            }
            continue;
        }

        steer_ai_car(car);

        // Traffic stops for the player standing in front of it.
        float ax = car->x + DIR_DX[car->dir] * 6;
        float ay = car->y + DIR_DY[car->dir] * 6;
        if(!game->player.in_car && gtf_dist_sq(ax, ay, game->player.x, game->player.y) < 5 * 5) continue;

        float nx = car->x + DIR_DX[car->dir] * car->speed;
        float ny = car->y + DIR_DY[car->dir] * car->speed;
        if(is_car_lane(gtf_tile_at(nx, ny))) {
            car->x = nx;
            car->y = ny;
        } else {
            car->dir = opposite(car->dir);
        }

        if(!car->reserved && gtf_dist_sq(car->x, car->y, game->player.x, game->player.y) >
                                 DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
            place_car(game, car, true);
        }
    }
}

// --- Damage ---------------------------------------------------------------

void gtf_hurt_player(GTFGame* game, int damage) {
    Player* p = &game->player;
    int absorbed = p->armor < damage ? p->armor : damage;
    p->armor -= absorbed;
    damage -= absorbed;
    game->player.health -= damage;
    game->shake = 6;
    gtf_buzz(game, false);
    if(game->player.health <= 0) {
        game->player.health = 0;
        game->state = GameStateDead;
    }
}

static void explode(GTFGame* game, float x, float y);

static void damage_heli(GTFGame* game, int damage) {
    Heli* h = &game->heli;
    if(!h->active) return;
    h->hp -= damage;
    if(h->hp <= 0) {
        h->active = false;
        game->player.money += 1000;
        game->stats.helis_downed++;
        gtf_story_vehicle_destroyed(game, false);
        explode(game, h->x, h->y);
    }
}

static void damage_tank(GTFGame* game, int damage) {
    Tank* t = &game->tank;
    if(!t->active) return;
    t->hp -= damage;
    if(t->hp <= 0) {
        t->active = false;
        game->player.money += 1500;
        game->stats.tanks_destroyed++;
        gtf_story_vehicle_destroyed(game, true);
        explode(game, t->x, t->y);
    }
}

void gtf_panic(GTFGame* game, float x, float y) {
    alarm(game, x, y, 90, false);
}

// Cars smoke when badly damaged, catch fire at zero and explode a few seconds later.
void gtf_damage_car(GTFGame* game, int index, int amount) {
    Car* car = &game->cars[index];
    if(!car->active || car->fire) return;
    if(car->mods & CAR_MOD_ARMOR) amount = (amount + 1) / 2;
    int health = car->health - amount;
    car->health = (int8_t)(health < 0 ? 0 : health);
    if(car->health > 0) return;
    car->fire = 3 * TICKS_PER_SECOND;
    if(game->player.in_car && game->player.car_index == index) {
        gtf_show_message(game, "It's on fire! Get out!");
        gtf_buzz(game, true);
    }
}

static void blow_up_car(GTFGame* game, int index) {
    Car* car = &game->cars[index];
    Player* p = &game->player;
    float x = car->x, y = car->y;
    bool with_player = p->in_car && p->car_index == index;
    if(with_player) {
        p->in_car = false;
        p->car_index = -1;
        p->car_speed = 0;
    }
    car->active = false;
    car->occupied = false;
    car->fire = 0;
    game->stats.cars_blown_up++;
    spawn_particle(game, ParticleScorch, x, y, 0, 0, 250);
    explode(game, x, y);
    if(with_player && game->state == GameStatePlaying) gtf_hurt_player(game, 60);
}

static void update_vehicle_damage(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active) continue;
        if(car->fire) {
            if(game->tick % 3 == 0) {
                spawn_particle(
                    game, ParticleFire, car->x + rand_range(-3, 3), car->y + rand_range(-3, 3), 0, -0.3f, 6);
            }
            if(--car->fire == 0) blow_up_car(game, i);
            if(game->state != GameStatePlaying) return;
        } else if(car->health < 40 && game->tick % 6 == 0) {
            spawn_particle(game, ParticleSmoke, car->x, car->y - 3, (float)rand_range(-2, 2) / 10.0f, -0.4f, 12);
        }
    }
}

void gtf_enemy_shot(GTFGame* game, float x, float y) {
    float vx, vy;
    aim(game->player.x - x, game->player.y - y, BULLET_SPEED, &vx, &vy);
    spawn_bullet(game, x, y, vx, vy, false, BulletNormal, 30, 1);
}

void gtf_smoke(GTFGame* game, float x, float y) {
    for(int i = 0; i < 6; i++) {
        spawn_particle(
            game, ParticleSmoke, x + rand_range(-4, 4), y + rand_range(-4, 4),
            (float)rand_range(-4, 4) / 10.0f, (float)rand_range(-4, 4) / 10.0f, 10);
    }
}

static void explode(GTFGame* game, float x, float y) {
    spawn_particle(game, ParticleExplosion, x, y, 0, 0, 12);
    spawn_particle(game, ParticleScorch, x, y, 0, 0, 200);
    spawn_sparks(game, x, y);
    game->shake = 8;
    const float r2 = 16 * 16;
    if(gtf_dist_sq(game->player.x, game->player.y, x, y) < 60 * 60) gtf_buzz(game, true);

    if(gtf_dist_sq(game->heli.x, game->heli.y, x, y) < r2) damage_heli(game, 6);
    if(gtf_dist_sq(game->tank.x, game->tank.y, x, y) < r2) damage_tank(game, 6);

    Player* p = &game->player;
    if(gtf_dist_sq(p->x, p->y, x, y) < r2) gtf_hurt_player(game, p->in_car ? 25 : 40);
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(npc->active && gtf_dist_sq(npc->x, npc->y, x, y) < r2) kill_npc(game, npc, 0);
    }
    for(int i = 0; i < MAX_COPS; i++) {
        Cop* cop = &game->cops[i];
        if(cop->active && gtf_dist_sq(cop->x, cop->y, x, y) < r2) {
            cop->active = false;
            game->stats.cops_wasted++;
        }
    }
    // Nearby vehicles are badly damaged; ones already hurt catch fire and blow up in turn.
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(car->active && gtf_dist_sq(car->x, car->y, x, y) < r2) gtf_damage_car(game, i, 70);
    }
    alarm(game, x, y, 100, false);
}

// --- Police ---------------------------------------------------------------

static void spawn_cops_for_wanted(GTFGame* game) {
    if(game->player.wanted_level <= 0 || game->tick % 15 != 0) return;

    int active_cops = 0;
    for(int i = 0; i < MAX_COPS; i++) {
        if(game->cops[i].active) active_cops++;
    }
    int desired = game->player.wanted_level;
    if(desired > MAX_COPS) desired = MAX_COPS;
    if(active_cops >= desired) return;

    for(int i = 0; i < MAX_COPS; i++) {
        Cop* cop = &game->cops[i];
        if(cop->active) continue;
        bool in_car = game->player.wanted_level >= 3;
        float x, y;
        if(find_spot(game->player.x, game->player.y, 110, true, in_car ? is_car_lane : walkable, &x, &y)) {
            cop->x = x;
            cop->y = y;
            cop->in_car = in_car;
            cop->active = true;
            cop->stuck_timer = 0;
        }
        break;
    }
}

static void update_cops(GTFGame* game) {
    Player* p = &game->player;
    for(int i = 0; i < MAX_COPS; i++) {
        Cop* cop = &game->cops[i];
        if(!cop->active) continue;

        if(p->wanted_level <= 0 ||
           gtf_dist_sq(cop->x, cop->y, p->x, p->y) > DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
            cop->active = false;
            continue;
        }

        chase(
            &cop->x, &cop->y, &cop->dir, &cop->stuck_timer, p->x, p->y,
            cop->in_car ? COP_CAR_SPEED : COP_FOOT_SPEED, cop->in_car ? driveable : walkable);

        // Busted when caught on foot or sitting in a stopped car.
        if(gtf_dist_sq(cop->x, cop->y, p->x, p->y) < 7 * 7 && (!p->in_car || p->car_speed < 0.5f)) {
            game->state = GameStateBusted;
            return;
        }

        if(p->wanted_level >= 4 && (game->tick + i * 7) % 30 == 0) {
            float vx, vy;
            aim(p->x - cop->x, p->y - cop->y, BULLET_SPEED, &vx, &vy);
            spawn_bullet(game, cop->x, cop->y, vx, vy, false, BulletNormal, 30, 1);
        }
    }
}

// Helicopter: from 4 stars, flies over buildings and strafes the player.
static void update_heli(GTFGame* game) {
    Heli* h = &game->heli;
    Player* p = &game->player;
    if(!h->active) {
        if(p->wanted_level >= 4 && game->tick % 40 == 0) {
            memset(h, 0, sizeof(Heli));
            h->active = true;
            h->x = p->x + (rand_range(0, 1) ? 110 : -110);
            h->y = p->y - 70;
            h->hp = 6;
            h->fire_timer = 60;
        }
        return;
    }
    if(p->wanted_level < 4 || gtf_dist_sq(h->x, h->y, p->x, p->y) > 260 * 260) {
        h->active = false;
        return;
    }

    static const int8_t orbit[][2] = {{28, -18}, {-28, -18}, {-28, 18}, {28, 18}};
    const int8_t* o = orbit[(game->tick / 80) % 4];
    float dvx, dvy;
    aim(p->x + o[0] - h->x, p->y + o[1] - h->y, HELI_SPEED, &dvx, &dvy);
    h->vx += (dvx - h->vx) * 0.08f;
    h->vy += (dvy - h->vy) * 0.08f;
    h->x += h->vx;
    h->y += h->vy;

    if(--h->fire_timer <= 0) {
        float vx, vy;
        aim(p->x - h->x, p->y - h->y, 3.5f, &vx, &vy);
        spawn_bullet(game, h->x, h->y, vx, vy, false, BulletAir, 40, 1);
        h->fire_timer = 35;
    }
}

// Tank: at 5 stars, rolls through traffic and shells the player.
static void update_tank(GTFGame* game) {
    Tank* t = &game->tank;
    Player* p = &game->player;
    if(!t->active) {
        float x, y;
        if(p->wanted_level >= 5 && game->tick % 60 == 0 &&
           find_spot(p->x, p->y, 120, true, is_car_lane, &x, &y)) {
            memset(t, 0, sizeof(Tank));
            t->active = true;
            t->x = x;
            t->y = y;
            t->hp = 12;
            t->fire_timer = 80;
        }
        return;
    }
    if(p->wanted_level < 5 || gtf_dist_sq(t->x, t->y, p->x, p->y) > 260 * 260) {
        t->active = false;
        return;
    }

    chase(&t->x, &t->y, &t->dir, &t->stuck_timer, p->x, p->y, TANK_SPEED, driveable);
    aim(p->x - t->x, p->y - t->y, 1.0f, &t->aim_x, &t->aim_y);

    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active || gtf_dist_sq(car->x, car->y, t->x, t->y) > 9 * 9) continue;
        if(car->occupied) {
            if(game->tick % 4 == 0) {
                gtf_hurt_player(game, 4);
                gtf_damage_car(game, i, 6);
            }
        } else if(!car->fire) {
            gtf_damage_car(game, i, 100);
            game->shake = 4;
        }
    }
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(npc->active && gtf_dist_sq(npc->x, npc->y, t->x, t->y) < 7 * 7) kill_npc(game, npc, 0);
    }
    if(!p->in_car && gtf_dist_sq(p->x, p->y, t->x, t->y) < 7 * 7 && game->tick % 4 == 0) {
        gtf_hurt_player(game, 10);
    }

    if(--t->fire_timer <= 0 && gtf_dist_sq(t->x, t->y, p->x, p->y) < 110 * 110 &&
       line_of_sight(t->x, t->y, p->x, p->y)) {
        spawn_bullet(
            game, t->x + t->aim_x * 8, t->y + t->aim_y * 8, t->aim_x * SHELL_SPEED,
            t->aim_y * SHELL_SPEED, false, BulletShell, 50, 6);
        spawn_particle(game, ParticleFlash, t->x + t->aim_x * 9, t->y + t->aim_y * 9, 0, 0, 2);
        t->fire_timer = 70;
    }
}

// --- Bullets --------------------------------------------------------------

static bool hit_box(Bullet* b, float x, float y, float half) {
    return check_collision(b->x - 1, b->y - 1, 2, 2, x - half, y - half, half * 2, half * 2);
}

// Rockets blow up on whatever they touch; bullets deal their own damage.
static bool impact(GTFGame* game, Bullet* b) {
    b->active = false;
    if(b->kind == BulletShell) {
        explode(game, b->x, b->y);
        return true;
    }
    return false;
}

static void bullet_from_player(GTFGame* game, Bullet* b) {
    for(int n = 0; n < MAX_NPCS && b->active; n++) {
        NPC* npc = &game->npcs[n];
        if(npc->active && hit_box(b, npc->x, npc->y, 2.5f)) {
            if(!impact(game, b)) hurt_npc(game, npc, b->damage, 100);
        }
    }
    for(int c = 0; c < MAX_COPS && b->active; c++) {
        Cop* cop = &game->cops[c];
        if(!cop->active || !hit_box(b, cop->x, cop->y, 3)) continue;
        if(impact(game, b)) break;
        if(cop->in_car) {
            spawn_sparks(game, cop->x, cop->y);
        } else {
            spawn_particle(game, ParticleSplat, cop->x, cop->y, 0, 0, 150);
        }
        cop->active = false;
        game->player.money += 500;
        game->stats.cops_wasted++;
        bump_wanted(game, 1);
        alarm(game, cop->x, cop->y, 70, true);
    }
    for(int c = 0; c < MAX_CARS && b->active; c++) {
        Car* car = &game->cars[c];
        if(!car->active || car->occupied || !hit_box(b, car->x, car->y, 4)) continue;
        spawn_sparks(game, b->x, b->y);
        if(!impact(game, b)) gtf_damage_car(game, c, b->damage * 10);
    }
    Tank* t = &game->tank;
    if(b->active && t->active && hit_box(b, t->x, t->y, 6)) {
        spawn_sparks(game, b->x, b->y);
        if(!impact(game, b)) damage_tank(game, b->damage);
    }
}

static void update_bullets(GTFGame* game) {
    Player* p = &game->player;
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(!b->active) continue;

        b->x += b->vx;
        b->y += b->vy;

        // The helicopter flies above the rooftops, so it can be hit over buildings too.
        Heli* h = &game->heli;
        if(b->from_player && h->active && hit_box(b, h->x, h->y, 7)) {
            spawn_sparks(game, b->x, b->y);
            if(!impact(game, b)) damage_heli(game, b->damage);
            continue;
        }

        bool expired = b->ttl > 0 && --b->ttl == 0;
        TileType t = gtf_tile_at(b->x, b->y);
        bool blocked = b->kind != BulletAir && t == TileBuilding;
        if(expired || blocked) {
            if(b->kind == BulletShell) {
                explode(game, b->x, b->y);
            } else if(t == TileBuilding) {
                spawn_sparks(game, b->x, b->y);
            }
            b->active = false;
            continue;
        }

        if(b->from_player) {
            bullet_from_player(game, b);
        } else if(hit_box(b, p->x, p->y, p->in_car ? 3.5f : 2.5f)) {
            b->active = false;
            if(b->kind == BulletShell) {
                explode(game, b->x, b->y);
            } else if(p->in_car) {
                // The car takes most of the hit.
                spawn_sparks(game, b->x, b->y);
                gtf_damage_car(game, p->car_index, 8);
                gtf_hurt_player(game, 2);
            } else {
                spawn_sparks(game, b->x, b->y);
                gtf_hurt_player(game, 20);
            }
        }
        if(game->state != GameStatePlaying) return;
    }
}

static void update_wanted(GTFGame* game) {
    if(game->player.wanted_level > 0 && --game->player.wanted_timer <= 0) {
        game->player.wanted_level--;
        if(game->player.wanted_level > 0) game->player.wanted_timer = WANTED_DECAY_TICKS;
    }
}

// --- Player ---------------------------------------------------------------

static void enter_car(GTFGame* game, int index);

bool gtf_spawn_player_car(GTFGame* game, uint8_t type, float x, float y) {
    float cx, cy;
    if(!find_spot(x, y, 24, false, is_car_lane, &cx, &cy) && !find_spot(x, y, 40, false, driveable, &cx, &cy)) {
        return false;
    }
    int slot = -1;
    float far = -1;
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active) {
            slot = i;
            break;
        }
        float d = gtf_dist_sq(car->x, car->y, game->player.x, game->player.y);
        if(!car->occupied && d > far) {
            far = d;
            slot = i;
        }
    }
    if(slot < 0) return false;
    Car* car = &game->cars[slot];
    memset(car, 0, sizeof(Car));
    car->x = cx;
    car->y = cy;
    car->active = true;
    car->type = type;
    car->owned = true;
    car->health = 100;
    car->dir = (Direction)rand_range(0, 3);
    enter_car(game, slot);
    return true;
}

// A parked mission car (or moored boat) near a spot; traffic will not recycle it.
int gtf_spawn_parked_car(GTFGame* game, uint8_t model, float x, float y) {
    float cx, cy;
    bool boat = gtf_car_models[model].kind == GTF_KIND_BOAT;
    if(boat) {
        // Moor it right at the shore so it can be boarded from land.
        bool found = false;
        int tx0 = (int)x / TILE_SIZE, ty0 = (int)y / TILE_SIZE;
        for(int r = 0; r < 24 && !found; r++) {
            for(int dy = -r; dy <= r && !found; dy++) {
                for(int dx = -r; dx <= r && !found; dx++) {
                    if(abs(dx) != r && abs(dy) != r) continue;
                    int tx = tx0 + dx, ty = ty0 + dy;
                    if(gtf_get_tile(tx, ty) != TileWater) continue;
                    if(!gtf_tile_walkable(gtf_get_tile(tx + 1, ty)) && !gtf_tile_walkable(gtf_get_tile(tx - 1, ty)) &&
                       !gtf_tile_walkable(gtf_get_tile(tx, ty + 1)) && !gtf_tile_walkable(gtf_get_tile(tx, ty - 1))) {
                        continue;
                    }
                    cx = (float)(tx * TILE_SIZE + TILE_SIZE / 2);
                    cy = (float)(ty * TILE_SIZE + TILE_SIZE / 2);
                    found = true;
                }
            }
        }
        if(!found) return -1;
    } else if(!find_spot(x, y, 40, false, is_car_lane, &cx, &cy) && !find_spot(x, y, 60, false, driveable, &cx, &cy)) {
        return -1;
    }
    int slot = -1;
    float far = -1;
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active) {
            slot = i;
            break;
        }
        float d = gtf_dist_sq(car->x, car->y, game->player.x, game->player.y);
        if(!car->occupied && !car->reserved && d > far) {
            far = d;
            slot = i;
        }
    }
    if(slot < 0) return -1;
    Car* car = &game->cars[slot];
    memset(car, 0, sizeof(Car));
    car->x = cx;
    car->y = cy;
    car->active = true;
    car->type = model;
    car->health = 100;
    car->reserved = true;
    car->dir = (Direction)rand_range(0, 3);
    return slot;
}

static void exit_car(GTFGame* game);

// The buyer drives the delivered car away and the player steps out.
void gtf_hand_over_car(GTFGame* game) {
    Player* p = &game->player;
    if(!p->in_car) return;
    int index = p->car_index;
    exit_car(game);
    if(!p->in_car) game->cars[index].active = false;
}

static int nearest_free_car(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        float reach = kind_of(car) == GTF_KIND_BOAT ? 13 : 10;
        if(car->active && !car->occupied && !car->fire &&
           gtf_dist_sq(game->player.x, game->player.y, car->x, car->y) < reach * reach) {
            return i;
        }
    }
    return -1;
}

static void enter_car(GTFGame* game, int index) {
    Car* car = &game->cars[index];
    Player* p = &game->player;
    p->in_car = true;
    p->car_index = index;
    p->car_speed = 0;
    p->dir = car->dir;
    p->x = car->x;
    p->y = car->y;
    car->occupied = true;
    gtf_show_message(game, gtf_car_models[car->type].name);
    // Every car comes tuned to some station; bikes have no radio.
    if(car->radio == 0) car->radio = (uint8_t)rand_range(1, gtf_radio_count());
    if(kind_of(car) != GTF_KIND_BIKE && game->settings.radio) game->radio_banner = game->tick + RADIO_BANNER_TICKS;
    if(car->owned) return;
    game->stats.cars_stolen++;
    p->money += 50;
    if(p->wanted_level < 1) bump_wanted(game, 1);
    alarm(game, car->x, car->y, 50, true);
}

static void exit_car(GTFGame* game) {
    Player* p = &game->player;
    Car* car = &game->cars[p->car_index];
    if(kind_of(car) == GTF_KIND_BOAT) {
        // Step ashore onto the nearest land.
        static const int8_t shore[][2] = {{8, 0}, {-8, 0}, {0, 8}, {0, -8}, {8, 8}, {-8, 8}, {8, -8}, {-8, -8},
                                          {14, 0}, {-14, 0}, {0, 14}, {0, -14}};
        for(size_t i = 0; i < sizeof(shore) / sizeof(shore[0]); i++) {
            float nx = car->x + shore[i][0], ny = car->y + shore[i][1];
            if(!gtf_tile_walkable(gtf_tile_at(nx, ny))) continue;
            car->occupied = false;
            car->speed = 0;
            p->in_car = false;
            p->car_index = -1;
            p->car_speed = 0;
            p->x = nx;
            p->y = ny;
            return;
        }
        gtf_show_message(game, "Too far from shore");
        return;
    }
    car->occupied = false;
    car->speed = 0;
    p->in_car = false;
    p->car_index = -1;
    p->car_speed = 0;

    // Step out to the side of the car if there is room.
    bool vertical = car->dir == DirUp || car->dir == DirDown;
    const float offsets[][2] = {{7, 0}, {-7, 0}, {0, 7}, {0, -7}};
    for(int i = 0; i < 4; i++) {
        int k = vertical ? i : (i + 2) % 4;
        float nx = car->x + offsets[k][0];
        float ny = car->y + offsets[k][1];
        if(gtf_tile_walkable(gtf_tile_at(nx, ny))) {
            p->x = nx;
            p->y = ny;
            return;
        }
    }
    p->x = car->x;
    p->y = car->y;
}

static const char* const WEAPON_NAMES[WEAPON_COUNT] = {
    "Unarmed", "Pistol", "SMG", "Shotgun", "Rocket launcher"};
static const uint8_t WEAPON_COOLDOWN[WEAPON_COUNT] = {0, 6, 3, 14, 30};

// Switches to the next weapon that has ammo, ending with bare hands.
static void cycle_weapon(GTFGame* game, bool announce) {
    Player* p = &game->player;
    int w = p->weapon;
    for(int i = 0; i < WEAPON_COUNT; i++) {
        w = (w + 1) % WEAPON_COUNT;
        if(w == WeaponNone || p->ammo[w] > 0) break;
    }
    p->weapon = (WeaponType)w;
    if(announce) gtf_show_message(game, WEAPON_NAMES[w]);
}

static void fire_weapon(GTFGame* game) {
    Player* p = &game->player;
    if(!gtf_armed(p) || p->fire_cooldown > 0) return;
    float dx = DIR_DX[p->dir], dy = DIR_DY[p->dir];
    float sx = -dy, sy = dx;
    switch(p->weapon) {
    case WeaponPistol:
        spawn_bullet(game, p->x, p->y, dx * BULLET_SPEED, dy * BULLET_SPEED, true, BulletNormal, 30, 1);
        break;
    case WeaponSMG: {
        float spread = (float)rand_range(-3, 3) / 10.0f;
        spawn_bullet(
            game, p->x, p->y, (dx + sx * spread) * 4.5f, (dy + sy * spread) * 4.5f, true,
            BulletNormal, 26, 1);
        break;
    }
    case WeaponShotgun:
        for(int k = -1; k <= 1; k++) {
            spawn_bullet(
                game, p->x, p->y, (dx + sx * k * 0.25f) * BULLET_SPEED,
                (dy + sy * k * 0.25f) * BULLET_SPEED, true, BulletNormal, 12, 2);
        }
        break;
    case WeaponRocket:
        spawn_bullet(
            game, p->x + dx * 4, p->y + dy * 4, dx * SHELL_SPEED, dy * SHELL_SPEED, true,
            BulletShell, 40, 6);
        break;
    default:
        return;
    }
    spawn_particle(game, ParticleFlash, p->x + dx * 5, p->y + dy * 5, 0, 0, 2);
    // Gunshots are heard around the corner, not just seen.
    alarm(game, p->x, p->y, 80, false);
    p->fire_cooldown = WEAPON_COOLDOWN[p->weapon];
    if(--p->ammo[p->weapon] == 0) cycle_weapon(game, false);
}

static void pickup_items(GTFGame* game) {
    Player* p = &game->player;
    for(int i = 0; i < GTF_WEAPON_COUNT; i++) {
        if(game->weapon_timer[i] > 0) {
            game->weapon_timer[i]--;
            continue;
        }
        if(p->in_car) continue;
        float wx = gtf_weapon_spots[i].tx * TILE_SIZE + TILE_SIZE / 2;
        float wy = gtf_weapon_spots[i].ty * TILE_SIZE + TILE_SIZE / 2;
        if(gtf_dist_sq(p->x, p->y, wx, wy) < 6 * 6) {
            int ammo = p->ammo[WeaponPistol] + 20;
            p->ammo[WeaponPistol] = (uint8_t)(ammo > 99 ? 99 : ammo);
            if(p->weapon == WeaponNone) p->weapon = WeaponPistol;
            gtf_show_message(game, "Pistol +20");
            game->weapon_timer[i] = WEAPON_RESPAWN_TICKS;
        }
    }

    if(!p->in_car && gtf_tile_at(p->x, p->y) == TilePark && p->health < 100 && game->tick % 30 == 0) {
        p->health += 5;
        if(p->health > 100) p->health = 100;
    }
}

static const char* nearest_place(const GTFPlace* places, int count, int tx, int ty) {
    const char* name = NULL;
    int best = 0;
    for(int i = 0; i < count; i++) {
        int dx = places[i].tx - tx;
        int dy = places[i].ty - ty;
        int d = dx * dx + dy * dy;
        if(d < places[i].radius * places[i].radius && (!name || d < best)) {
            best = d;
            name = places[i].name;
        }
    }
    return name;
}

static void update_area_name(GTFGame* game) {
    if(game->message_timer > 0) game->message_timer--;
    if(game->tick % 10 != 0) return;
    int tx = (int)game->player.x / TILE_SIZE;
    int ty = (int)game->player.y / TILE_SIZE;
    game->area_name = nearest_place(gtf_landmarks, GTF_LANDMARK_COUNT, tx, ty);
    if(!game->area_name) {
        game->area_name = nearest_place(gtf_districts, GTF_DISTRICT_COUNT, tx, ty);
    }
}

static int held_dir(GTFGame* game) {
    if(game->keys_held & (1 << game->last_key_dir)) return game->last_key_dir;
    for(int d = 0; d < 4; d++) {
        if(game->keys_held & (1 << d)) return d;
    }
    return -1;
}

static void update_player(GTFGame* game) {
    Player* p = &game->player;
    int key = held_dir(game);

    if(!p->in_car) {
        if(key >= 0) {
            p->dir = (Direction)key;
            try_move(&p->x, &p->y, p->dir, PLAYER_WALK_SPEED, walkable);
            p->anim++;
        }
        return;
    }

    Car* car = &game->cars[p->car_index];
    uint8_t kind = kind_of(car);
    float grip = kind == GTF_KIND_BOAT ? 1.0f : gtf_weather_grip(game);
    if(key < 0) {
        p->car_speed -= CAR_FRICTION;
    } else if((Direction)key == p->dir) {
        p->car_speed += gtf_car_models[car->type].accel;
    } else if((Direction)key == opposite(p->dir)) {
        if(p->car_speed > 1.5f && game->tick % 2 == 0) {
            spawn_particle(
                game, ParticleSmoke, car->x - DIR_DX[p->dir] * 6, car->y - DIR_DY[p->dir] * 6,
                (float)rand_range(-3, 3) / 10.0f, (float)rand_range(-3, 3) / 10.0f, 10);
        }
        p->car_speed -= CAR_BRAKE * grip;
        if(p->car_speed <= 0) {
            p->dir = (Direction)key;
            p->car_speed = gtf_car_models[car->type].accel;
        }
    } else {
        p->dir = (Direction)key;
        if(p->car_speed < 1.0f) p->car_speed = 1.0f;
    }
    if(p->car_speed < 0) p->car_speed = 0;
    float top = gtf_car_models[car->type].top_speed * grip * ((car->mods & CAR_MOD_ENGINE) ? 1.2f : 1.0f);
    if(p->car_speed > top) p->car_speed = top;

    car->dir = p->dir;
    if(p->car_speed > 0) {
        float before_x = car->x, before_y = car->y;
        try_move(&car->x, &car->y, car->dir, p->car_speed, vehicle_rule(kind));
        if(car->x == before_x && car->y == before_y) {
            if(p->car_speed >= 2.0f) {
                game->shake = 5;
                spawn_sparks(game, car->x + DIR_DX[car->dir] * 6, car->y + DIR_DY[car->dir] * 6);
                gtf_damage_car(game, p->car_index, (int)((p->car_speed - 1.5f) * 10));
                if(p->car_speed >= 3.5f) gtf_buzz(game, false);
                if(kind == GTF_KIND_BIKE && p->car_speed >= 3.0f) {
                    // Hard crash on a bike: you go over the handlebars.
                    p->car_speed = 0;
                    exit_car(game);
                    gtf_hurt_player(game, 10);
                    gtf_show_message(game, "Ouch!");
                    return;
                }
            }
            p->car_speed = 0;
        }
        // Running into other vehicles.
        for(int i = 0; i < MAX_CARS; i++) {
            Car* other = &game->cars[i];
            if(i == p->car_index || !other->active || (kind_of(other) == GTF_KIND_BOAT) != (kind == GTF_KIND_BOAT)) {
                continue;
            }
            if(gtf_dist_sq(car->x, car->y, other->x, other->y) > 7 * 7) continue;
            car->x = before_x;
            car->y = before_y;
            if(p->car_speed >= 1.5f) {
                int damage = (int)(p->car_speed * 5);
                gtf_damage_car(game, i, damage);
                gtf_damage_car(game, p->car_index, damage / 2);
                spawn_sparks(game, (car->x + other->x) / 2, (car->y + other->y) / 2);
                game->shake = 3;
                gtf_buzz(game, false);
            }
            other->bump = 40;
            p->car_speed *= 0.3f;
            break;
        }
        if(kind == GTF_KIND_BOAT && game->tick % 3 == 0) {
            spawn_particle(game, ParticleWake, car->x - DIR_DX[car->dir] * 6, car->y - DIR_DY[car->dir] * 6, 0, 0, 14);
        }
    }
    p->x = car->x;
    p->y = car->y;

    if(p->car_speed >= 1.0f && kind != GTF_KIND_BOAT) {
        for(int n = 0; n < MAX_NPCS; n++) {
            NPC* npc = &game->npcs[n];
            if(!npc->active) continue;
            if(check_collision(car->x - 3, car->y - 3, 6, 6, npc->x - 2, npc->y - 3, 4, 6)) {
                game->shake = 3;
                kill_npc(game, npc, 150);
            }
        }
    }
}

// One step of the world. Stops early once the player is wasted or busted.
static void play_tick(GTFGame* game) {
    for(int d = 0; d < 4; d++) {
        if(game->tap_ticks[d] && --game->tap_ticks[d] == 0 && !(game->pad_held & (1 << d))) {
            game->keys_held &= (uint8_t)~(1 << d);
        }
    }
    if(!game->controls_shown) {
        // The first time play starts, show how it works.
        game->controls_shown = true;
        game->controls_until = game->tick + CONTROLS_TICKS;
    }
    update_player(game);
    gtf_map_focus(game->player.x, game->player.y);
    if(game->player.fire_cooldown > 0) game->player.fire_cooldown--;
    // The SMG keeps firing while OK is held.
    if(game->ok_held && game->player.weapon == WeaponSMG && !game->player.in_car) fire_weapon(game);
    if(game->state != GameStatePlaying) return;
    update_npcs(game);
    update_car_ai(game);
    update_vehicle_damage(game);
    if(game->state != GameStatePlaying) return;
    update_wanted(game);
    spawn_cops_for_wanted(game);
    update_cops(game);
    if(game->state != GameStatePlaying) return;
    update_heli(game);
    update_tank(game);
    update_bullets(game);
    if(game->state != GameStatePlaying) return;
    pickup_items(game);
    gtf_shops_tick(game);
    if(game->state != GameStatePlaying) return;
    gtf_property_tick(game);
    if(game->state != GameStatePlaying) return;
    gtf_job_tick(game);
    gtf_rampage_tick(game);
    gtf_awards_tick(game);
    gtf_ubahn_tick(game);
    gtf_bribe_tick(game);
    gtf_extras_tick(game);
    update_particles(game);
    update_area_name(game);
    update_camera(game);
    gtf_story_tick(game);
}

static void radio_tick(GTFGame* game);

void gtf_game_tick(GTFGame* game) {
    game->tick++;

    if(game->state == GameStateLoading) {
        gtf_loading_tick(game);
        return;
    }
    radio_tick(game);
    // Briefings come off the SD card here, on the game thread, never while drawing.
    if(game->state == GameStateBriefing) gtf_story_page_count(game);
    // The overview map only takes up RAM while a map is showing.
    if(game->state == GameStateMap || game->state == GameStateRealty) {
        gtf_overview_load();
    } else {
        gtf_overview_free();
    }
    if(game->state != GameStatePlaying) return;

    play_tick(game);

    if(game->state == GameStateDead || game->state == GameStateBusted) {
        if(game->state == GameStateDead) {
            game->stats.times_wasted++;
        } else {
            game->stats.times_busted++;
        }
        gtf_job_end(game, "Job over.");
        if(game->mode == ModeStory) gtf_story_fail(game, game->state == GameStateDead ? "WASTED" : "BUSTED");
    }
}

// --- Menus and input ------------------------------------------------------

#define MENU_ROWS 5

typedef enum {
    MenuResume,
    MenuMap,
    MenuJobs,
    MenuStats,
    MenuAwards,
    MenuSettings,
    MenuControls,
    MenuStory,
    MenuClassic,
    MenuQuit,
} MenuItem;

#define MENU_ITEM_COUNT MENU_MAX_ITEMS

static int menu_items(GTFGame* game, MenuItem* items) {
    int n = 0;
    if(game->has_game) {
        items[n++] = MenuResume;
        items[n++] = MenuMap;
        if(game->mode == ModeClassic) items[n++] = MenuJobs;
    }
    items[n++] = MenuStory;
    items[n++] = MenuClassic;
    items[n++] = MenuStats;
    items[n++] = MenuAwards;
    items[n++] = MenuSettings;
    items[n++] = MenuControls;
    items[n++] = MenuQuit;
    return n;
}

int gtf_menu_options(GTFGame* game, const char** labels) {
    static char story_label[24];
    MenuItem items[MENU_ITEM_COUNT];
    int n = menu_items(game, items);
    for(int i = 0; i < n; i++) {
        switch(items[i]) {
        case MenuResume:
            labels[i] = "Resume";
            break;
        case MenuMap:
            labels[i] = "City Map";
            break;
        case MenuJobs:
            labels[i] = game->job.type != JobNone ? "Odd Jobs (on duty)" : "Odd Jobs";
            break;
        case MenuStats:
            labels[i] = "Stats";
            break;
        case MenuSettings:
            labels[i] = "Settings";
            break;
        case MenuAwards:
            labels[i] = "Awards";
            break;
        case MenuControls:
            labels[i] = "Controls";
            break;
        case MenuStory:
            if(game->story.saved > 0) {
                snprintf(story_label, sizeof(story_label), "Story: Mission %d", game->story.saved + 1);
                labels[i] = story_label;
            } else {
                labels[i] = "Story Mode";
            }
            break;
        case MenuClassic:
            labels[i] = "Classic Mode";
            break;
        case MenuQuit:
            labels[i] = "Quit";
            break;
        }
    }
    return n;
}

static void clamp_map(GTFGame* game) {
    int max_x = GTF_OVERVIEW_W - SCREEN_W + 30, max_y = GTF_OVERVIEW_H - (SCREEN_H - 10) + 20;
    if(game->map_x < -30) game->map_x = -30;
    if(game->map_x > max_x) game->map_x = max_x;
    if(game->map_y < -20) game->map_y = -20;
    if(game->map_y > max_y) game->map_y = max_y;
}

static void handle_menu(GTFGame* game, InputKey key) {
    MenuItem items[MENU_ITEM_COUNT];
    int n = menu_items(game, items);
    switch(key) {
    case InputKeyUp:
        if(game->menu_selection > 0) game->menu_selection--;
        break;
    case InputKeyDown:
        if(game->menu_selection < n - 1) game->menu_selection++;
        break;
    case InputKeyOk:
        switch(items[game->menu_selection]) {
        case MenuJobs:
            game->jobs_sel = 0;
            game->jobs_note = NULL;
            game->state = GameStateJobs;
            break;
        case MenuStats:
            game->stats_scroll = 0;
            game->state = GameStateStats;
            break;
        case MenuAwards:
            game->awards_scroll = 0;
            game->state = GameStateAwards;
            break;
        case MenuControls:
            game->state = GameStateControls;
            break;
        case MenuSettings:
            game->settings_sel = 0;
            game->state = GameStateSettings;
            break;
        case MenuResume:
            game->keys_held = 0;
            game->ok_held = false;
            game->state = GameStatePlaying;
            break;
        case MenuMap:
            game->map_x = (int)game->player.x / (TILE_SIZE * GTF_OVERVIEW_SCALE) - SCREEN_W / 2;
            game->map_y = (int)game->player.y / (TILE_SIZE * GTF_OVERVIEW_SCALE) - (SCREEN_H - 10) / 2;
            game->map_filter = 0;
            clamp_map(game);
            gtf_overview_load();
            game->state = GameStateMap;
            break;
        case MenuStory:
            gtf_story_open(game);
            break;
        case MenuClassic:
            new_classic_game(game);
            break;
        case MenuQuit:
            game->running = false;
            break;
        }
        break;
    case InputKeyBack:
        game->running = false;
        break;
    default:
        break;
    }
    if(game->menu_selection < game->menu_scroll) game->menu_scroll = (uint8_t)game->menu_selection;
    if(game->menu_selection >= game->menu_scroll + MENU_ROWS) game->menu_scroll = (uint8_t)(game->menu_selection - MENU_ROWS + 1);
}

static void to_menu(GTFGame* game) {
    game->menu_selection = 0;
    game->menu_scroll = 0;
    game->state = GameStateMenu;
}

static int job_rows(GTFGame* game) {
    return (JOB_COUNT - 1) + (game->job.type != JobNone ? 1 : 0);
}

// Settings: vibration, loading music, weather.
#define SETTINGS_ROWS 5
#define STATS_ROWS STATS_ROW_COUNT

static bool* setting(GTFGame* game, int row) {
    bool* rows[SETTINGS_ROWS] = {
        &game->settings.vibration, &game->settings.music, &game->settings.radio, &game->settings.weather,
        &game->settings.intro};
    return rows[row];
}

static int briefing_pages(GTFGame* game) {
    int n = 0;
    n = gtf_story_page_count(game);
    if(n < 1) n = 1;
    return n;
}

static int key_to_dir(InputKey key) {
    switch(key) {
    case InputKeyUp: return DirUp;
    case InputKeyDown: return DirDown;
    case InputKeyLeft: return DirLeft;
    case InputKeyRight: return DirRight;
    default: return -1;
    }
}

// Back in a car or boat flips through the stations, then off.
static void next_station(GTFGame* game) {
    if(!game->settings.radio) {
        gtf_show_message(game, "Radio is off in Settings");
        return;
    }
    Car* car = &game->cars[game->player.car_index];
    if(car->radio == RADIO_OFF) {
        car->radio = 1;
    } else if(car->radio >= gtf_radio_count()) {
        car->radio = RADIO_OFF;
    } else {
        car->radio++;
    }
    game->radio_banner = game->tick + RADIO_BANNER_TICKS;
}

// The radio plays while you're at the wheel of a car or boat, and pauses for menus and shops.
static void radio_tick(GTFGame* game) {
    int want = -1;
    const Player* p = &game->player;
    if(game->state == GameStatePlaying && game->settings.radio && p->in_car && p->car_index >= 0) {
        const Car* car = &game->cars[p->car_index];
        if(kind_of(car) != GTF_KIND_BIKE && car->radio >= 1 && car->radio <= gtf_radio_count()) want = car->radio - 1;
    }
    gtf_radio_tune(want);
}

static void handle_play_input(GTFGame* game, InputEvent* input, int dir) {
    if(dir >= 0) {
        uint8_t bit = (uint8_t)(1 << dir);
        if(input->type == InputTypePress) {
            game->pad_held |= bit;
            game->keys_held |= bit;
            game->last_key_dir = (Direction)dir;
        } else if(input->type == InputTypeRelease) {
            game->pad_held &= (uint8_t)~bit;
            if(game->tap_ticks[dir] == 0) game->keys_held &= (uint8_t)~bit;
        } else if(input->type == InputTypeShort || !(game->pad_held & bit)) {
            // A tap takes a real step instead of a single pixel. Remotes (like the phone
            // app's) send taps and long presses without a held button, so those keep
            // going for a moment too. A real hold just carries on as it is.
            game->keys_held |= bit;
            game->last_key_dir = (Direction)dir;
            uint8_t ticks = input->type == InputTypeShort ? TAP_TICKS : TAP_TICKS * 2;
            if(game->tap_ticks[dir] < ticks) game->tap_ticks[dir] = ticks;
        }
        game->controls_until = 0; // they've found the controls
        return;
    }
    Player* p = &game->player;
    if(input->key == InputKeyOk) {
        if(input->type == InputTypeRelease) game->ok_held = false;
        if(input->type != InputTypePress) return;
        if(p->in_car) {
            exit_car(game);
            return;
        }
        int car = nearest_free_car(game);
        if(car >= 0) {
            enter_car(game, car);
        } else {
            game->ok_held = true;
            fire_weapon(game);
        }
    } else if(input->key == InputKeyBack) {
        if(input->type == InputTypeLong) {
            game->ok_held = false;
            to_menu(game);
        } else if(input->type == InputTypeShort) {
            if(p->in_car && kind_of(&game->cars[p->car_index]) != GTF_KIND_BIKE) {
                next_station(game);
            } else if(p->in_car) {
                exit_car(game);
            } else {
                cycle_weapon(game, true);
            }
        }
    }
}

// --- Cheats ------------------------------------------------------------------
// Eight arrows typed on the pause menu. U D L R are the arrows, oldest first.

typedef struct {
    const char* keys;
    const char* note;
} Cheat;

static const Cheat CHEATS[] = {
    {"UUDDLRLR", "All weapons and armor"},
    {"RRRRUUUU", "+$50,000"},
    {"LLLLDDDD", "Health and armor full"},
    {"DDDDDDUU", "Stars cleared"},
    {"UUUUUUDD", "Five stars!"},
    {"LRLRUUDD", "Hyperion delivered"},
    {"RLRLRLUD", "Weather changed"},
};

static uint16_t cheat_code(const char* keys) {
    uint16_t code = 0;
    for(int i = 0; i < 8; i++) {
        int d = keys[i] == 'U' ? DirUp : keys[i] == 'D' ? DirDown : keys[i] == 'L' ? DirLeft : DirRight;
        code = (uint16_t)((code << 2) | d);
    }
    return code;
}

static void apply_cheat(GTFGame* game, int which) {
    Player* p = &game->player;
    switch(which) {
    case 0:
        for(int w = WeaponPistol; w < WEAPON_COUNT; w++) p->ammo[w] = 99;
        p->armor = 100;
        break;
    case 1:
        p->money += 50000;
        break;
    case 2:
        p->health = 100;
        p->armor = 100;
        break;
    case 3:
        gtf_set_wanted(game, 0);
        break;
    case 4:
        gtf_set_wanted(game, 5);
        break;
    case 5:
        if(!gtf_spawn_player_car(game, GTF_MODEL_HYPERION, p->x, p->y)) {
            game->cheat_note = "No room for a car here";
            return;
        }
        break;
    default:
        game->weather = (Weather)((game->weather + 1) % 3);
        game->weather_timer = 120 * TICKS_PER_SECOND;
        break;
    }
    game->cheat_note = CHEATS[which].note;
}

static void cheat_key(GTFGame* game, int dir) {
    game->cheat_keys = (uint16_t)((game->cheat_keys << 2) | dir);
    if(game->cheat_count < 8) game->cheat_count++;
    if(game->cheat_count < 8) return; // a whole fresh code each time
    for(size_t i = 0; i < sizeof(CHEATS) / sizeof(CHEATS[0]); i++) {
        if(game->cheat_keys != cheat_code(CHEATS[i].keys)) continue;
        apply_cheat(game, (int)i);
        game->cheat_note_until = game->tick + 2 * TICKS_PER_SECOND;
        game->cheat_count = 0; // start over
        gtf_buzz(game, true);
        return;
    }
}

// Screens where Down moves a selection, scrolls or pans.
static bool down_scrolls(GameState state) {
    switch(state) {
    case GameStateMenu:
    case GameStateShop:
    case GameStateRealty:
    case GameStateDealer:
    case GameStateHouse:
    case GameStateJobs:
    case GameStateStats:
    case GameStateAwards:
    case GameStateUBahn:
    case GameStateSettings:
    case GameStateMap:
        return true;
    default:
        return false;
    }
}

// After a Down press has acted as OK, drops everything else it sends: the rest until it's let
// go, and a Short or Long arriving just after the release (the Flipper's order varies).
// Returns true if the event should be ignored.
static bool down_swallow(GTFGame* game, const InputEvent* e) {
    if(e->key != InputKeyDown) return false;
    if(e->type == InputTypePress) {
        game->down_used = false;
        game->down_grace = 0;
        return false;
    }
    if(e->type == InputTypeRelease) {
        bool used = game->down_used;
        if(used) game->down_grace = furi_get_tick() + 100;
        game->down_used = false;
        return used;
    }
    if(game->down_used) return true;
    return game->down_grace && (int32_t)(game->down_grace - furi_get_tick()) > 0;
}

// Down doubles as OK on every screen outside the game itself: a tap where there's nothing to
// scroll, a hold where there is. Returns false if the event should be dropped.
static bool down_as_ok(GTFGame* game, InputEvent* input, InputEvent* out) {
    *out = *input;
    if(input->key != InputKeyDown) return true;
    if(down_swallow(game, input)) return false;
    if(input->type == InputTypeRelease) return false;
    bool scrolls = down_scrolls(game->state);
    if(input->type == InputTypePress) {
        if(scrolls) return false; // wait: a tap moves, a hold selects
        out->key = InputKeyOk;
        game->down_used = true;
        return true;
    }
    if(!scrolls) return false;
    if(input->type == InputTypeShort) {
        out->type = InputTypePress;
        return true;
    }
    if(input->type == InputTypeLong) {
        out->key = InputKeyOk;
        out->type = InputTypePress;
        game->down_used = true;
        return true;
    }
    return false;
}

void gtf_game_handle_input(GTFGame* game, InputEvent* raw) {
    int dir = key_to_dir(raw->key);

    if(game->state == GameStatePlaying) {
        if(game->in_menu) {
            // Just back from a menu: the rest of the press that closed it (Back leaving a shop,
            // say) mustn't also act in the game, like switching weapon.
            game->in_menu = false;
            game->carry_key = game->menu_key;
            game->carry_grace = 0;
            game->menu_key = 0;
        }
        bool drop = false;
        if(game->carry_key && raw->key == game->carry_key - 1) {
            if(raw->type == InputTypePress) {
                game->carry_key = 0;
            } else if(raw->type == InputTypeRelease) {
                game->carry_grace = furi_get_tick() + 100;
                drop = true;
            } else if(!game->carry_grace || (int32_t)(game->carry_grace - furi_get_tick()) > 0) {
                drop = true;
            } else {
                game->carry_key = 0;
            }
        }
        // The rest of the Down that picked a menu item mustn't start you walking. (Both checks
        // see every event, so each keeps track of releases.)
        if(down_swallow(game, raw)) drop = true;
        if(drop) return;
        handle_play_input(game, raw, dir);
        return;
    }
    // Remember which key is down on a menu screen, in case it closes the menu.
    game->in_menu = true;
    if(raw->type == InputTypePress) {
        game->menu_key = (uint8_t)(raw->key + 1);
    } else if(raw->type == InputTypeRelease && game->menu_key == raw->key + 1) {
        game->menu_key = 0;
    }
    // Cheats are typed on the pause menu.
    if(game->state == GameStateMenu && game->has_game && dir >= 0 && raw->type == InputTypePress) {
        cheat_key(game, dir);
    }
    // A direction let go while a menu was up isn't held any more.
    if(dir >= 0 && raw->type == InputTypeRelease) game->pad_held &= (uint8_t)~(1 << dir);
    if(game->state == GameStateLoading) {
        gtf_loading_input(game, raw);
        // Down that skipped the slideshow mustn't also press OK on the title.
        if(raw->key == InputKeyDown) game->down_used = raw->type != InputTypeRelease;
        return;
    }
    InputEvent mapped;
    if(!down_as_ok(game, raw, &mapped)) return;
    InputEvent* input = &mapped;
    dir = key_to_dir(input->key);
    if(game->state == GameStateTitle && input->key == InputKeyOk &&
       (input->type == InputTypePress || input->type == InputTypeShort)) {
        // Short too: a tap that began on the loading screen still counts here.
        to_menu(game);
        return;
    }

    if(input->type != InputTypePress && input->type != InputTypeRepeat) return;
    bool press = input->type == InputTypePress;
    bool ok = press && input->key == InputKeyOk;
    bool back = press && input->key == InputKeyBack;

    switch(game->state) {
    case GameStateNoMap:
        if(ok || back) game->running = false;
        return;
    case GameStateLoading:
        return; // handled by gtf_loading_input
    case GameStateTitle:
        if(back) game->running = false;
        if(ok) to_menu(game);
        return;
    case GameStateMenu:
        // Repeats only move the cursor: still holding the Back that opened this menu must
        // not count as pressing Back again (which quits).
        if(press || input->key == InputKeyUp || input->key == InputKeyDown) handle_menu(game, input->key);
        return;
    case GameStateBriefing:
        if(press && game->story.page == 0 && (input->key == InputKeyLeft || input->key == InputKeyRight)) {
            gtf_story_pick(game, input->key == InputKeyRight ? 1 : -1);
        }
        if(ok && ++game->story.page >= briefing_pages(game)) gtf_story_start_mission(game);
        if(back) to_menu(game);
        return;
    case GameStateMissionPassed:
        if(ok || back) {
            gtf_story_next(game);
            if(back && game->state == GameStateBriefing) to_menu(game);
        }
        return;
    case GameStateMissionFailed:
        if(ok) gtf_story_start_mission(game);
        if(back) to_menu(game);
        return;
    case GameStateDead:
    case GameStateBusted:
        // Classic mode carries on from the nearest hospital or police station.
        if(ok && game->mode == ModeClassic) {
            gtf_respawn(game, game->state == GameStateDead ? ShopHospital : ShopPolice);
            return;
        }
        if(ok || back) {
            game->has_game = false;
            to_menu(game);
        }
        return;
    case GameStateStoryEnd:
        if(ok || back) {
            game->has_game = false;
            to_menu(game);
        }
        return;
    case GameStateShop: {
        const ShopItem* items;
        int n = gtf_shop_items((ShopType)gtf_shops[game->shop_open].type, &items) + (gtf_shop_can_rob(game) ? 1 : 0);
        if(input->key == InputKeyUp && game->shop_sel > 0) game->shop_sel--;
        if(input->key == InputKeyDown && game->shop_sel + 1 < n) game->shop_sel++;
        if(input->key == InputKeyUp || input->key == InputKeyDown) game->shop_note = NULL;
        if(ok) gtf_shop_buy(game);
        if(back) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        }
        return;
    }
    case GameStateRealty: {
        int step = 0;
        if(input->key == InputKeyUp) step = -1;
        if(input->key == InputKeyDown) step = 1;
        if(input->key == InputKeyLeft) step = -10;
        if(input->key == InputKeyRight) step = 10;
        if(step) {
            int sel = game->realty_sel + step;
            if(sel < 0) sel = 0;
            if(sel >= GTF_HOUSE_COUNT) sel = GTF_HOUSE_COUNT - 1;
            game->realty_sel = sel;
            game->realty_confirm = false;
            game->realty_note = NULL;
        }
        if(ok) gtf_realty_action(game);
        if(back) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        }
        return;
    }
    case GameStateDealer: {
        int step = 0;
        if(input->key == InputKeyUp || input->key == InputKeyLeft) step = -1;
        if(input->key == InputKeyDown || input->key == InputKeyRight) step = 1;
        if(step) {
            game->dealer_sel = (game->dealer_sel + step + GTF_DEALER_COUNT) % GTF_DEALER_COUNT;
            game->dealer_note = NULL;
        }
        if(ok) gtf_dealer_buy(game);
        if(back) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        }
        return;
    }
    case GameStateHouse: {
        int n = gtf_house_menu_items(game);
        if(input->key == InputKeyUp && game->house_sel > 0) game->house_sel--;
        if(input->key == InputKeyDown && game->house_sel + 1 < n) game->house_sel++;
        if(input->key == InputKeyUp || input->key == InputKeyDown) game->house_note = NULL;
        if(ok) gtf_house_action(game);
        if(back) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        }
        return;
    }
    case GameStateJobs: {
        int n = job_rows(game);
        if(input->key == InputKeyUp && game->jobs_sel > 0) game->jobs_sel--;
        if(input->key == InputKeyDown && game->jobs_sel + 1 < n) game->jobs_sel++;
        if(input->key == InputKeyUp || input->key == InputKeyDown) game->jobs_note = NULL;
        if(ok) {
            if(game->jobs_sel >= JOB_COUNT - 1) {
                gtf_job_end(game, "Off duty.");
                game->keys_held = 0;
                game->state = GameStatePlaying;
            } else {
                gtf_job_start(game, (JobType)(game->jobs_sel + 1));
            }
        }
        if(back) to_menu(game);
        return;
    }
    case GameStateStats:
        if(input->key == InputKeyUp && game->stats_scroll > 0) game->stats_scroll--;
        if(input->key == InputKeyDown && game->stats_scroll + 5 < STATS_ROWS) game->stats_scroll++;
        if(back || ok) to_menu(game);
        return;
    case GameStateSettings:
        if(input->key == InputKeyUp && game->settings_sel > 0) game->settings_sel--;
        if(input->key == InputKeyDown && game->settings_sel + 1 < SETTINGS_ROWS) game->settings_sel++;
        if(ok) {
            bool* v = setting(game, game->settings_sel);
            *v = !*v;
            if(game->settings_sel == 0 && *v) gtf_buzz(game, false);
        }
        if(back) {
            gtf_extras_save(game);
            to_menu(game);
        }
        return;
    case GameStateControls:
        if(ok || back) game->state = GameStateMenu;
        return;
    case GameStateUBahn:
        if(input->key == InputKeyUp && game->ubahn_sel > 0) game->ubahn_sel--;
        if(input->key == InputKeyDown && game->ubahn_sel + 1 < UBAHN_COUNT - 1) game->ubahn_sel++;
        if(input->key == InputKeyUp || input->key == InputKeyDown) game->ubahn_note = NULL;
        if(ok) gtf_ubahn_ride(game);
        if(back) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        }
        return;
    case GameStateAwards:
        if(input->key == InputKeyUp && game->awards_scroll > 0) game->awards_scroll--;
        if(input->key == InputKeyDown && game->awards_scroll + 5 < AWARD_COUNT) game->awards_scroll++;
        if(ok || back) game->state = GameStateMenu;
        return;
    case GameStateMap:
        if(dir >= 0) {
            static const int8_t MAP_DX[] = {0, 0, -6, 6};
            static const int8_t MAP_DY[] = {-6, 6, 0, 0};
            game->map_x += MAP_DX[dir];
            game->map_y += MAP_DY[dir];
            clamp_map(game);
        }
        if(ok) game->map_filter = (uint8_t)((game->map_filter + 1) % MAP_FILTER_COUNT);
        if(back) to_menu(game);
        return;
    case GameStatePlaying:
        break;
    }
}
