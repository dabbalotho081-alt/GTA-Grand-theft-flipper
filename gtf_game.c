#include "gtf.h"
#include "gtf_map.h"

static uint32_t rand_seed = 42;

static uint32_t gtf_rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed >> 16) & 0x7FFF;
}

static int rand_range(int lo, int hi) {
    return lo + (int)(gtf_rand() % (uint32_t)(hi - lo + 1));
}

static const int DIR_DX[] = {0, 0, -1, 1};
static const int DIR_DY[] = {-1, 1, 0, 0};

static Direction opposite(Direction d) {
    static const Direction opp[] = {DirDown, DirUp, DirRight, DirLeft};
    return opp[d];
}

static bool is_car_lane(TileType t) {
    return t == TileRoad || t == TileStreet;
}

static bool is_ped_area(TileType t) {
    return t == TileFoot || t == TilePark;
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

static void bump_wanted(GTFGame* game, int amount) {
    game->player.wanted_level += amount;
    if(game->player.wanted_level > 5) game->player.wanted_level = 5;
    game->player.wanted_timer = WANTED_DECAY_TICKS;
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

static bool walkable(TileType t) {
    return gtf_tile_walkable(t);
}

static bool driveable(TileType t) {
    return gtf_tile_driveable(t);
}

static void place_car(GTFGame* game, Car* car, bool offscreen) {
    float x, y;
    if(!find_spot(game->player.x, game->player.y, 160, offscreen, is_car_lane, &x, &y)) {
        car->active = false;
        return;
    }
    car->x = x;
    car->y = y;
    car->active = true;
    car->occupied = false;
    car->speed = (float)rand_range(1, 2);
    car->dir = (Direction)rand_range(0, 3);
    car->type = (uint8_t)rand_range(0, GTF_CAR_TYPES - 1);
}

static void place_npc(GTFGame* game, NPC* npc, bool offscreen) {
    float x, y;
    if(!find_spot(game->player.x, game->player.y, 140, offscreen, is_ped_area, &x, &y)) {
        npc->active = false;
        return;
    }
    npc->x = x;
    npc->y = y;
    npc->active = true;
    npc->dir = (Direction)rand_range(0, 3);
    npc->walk_timer = rand_range(30, 90);
}

static float dist_sq(float ax, float ay, float bx, float by) {
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

void gtf_game_init(GTFGame* game) {
    FuriMutex* mutex = game->mutex;
    memset(game, 0, sizeof(GTFGame));
    game->mutex = mutex;
    game->running = true;
    game->state = GameStateTitle;
}

static void new_game(GTFGame* game) {
    memset(&game->player, 0, sizeof(Player));
    memset(game->cars, 0, sizeof(game->cars));
    memset(game->npcs, 0, sizeof(game->npcs));
    memset(game->cops, 0, sizeof(game->cops));
    memset(game->bullets, 0, sizeof(game->bullets));
    memset(game->particles, 0, sizeof(game->particles));
    memset(game->weapon_timer, 0, sizeof(game->weapon_timer));
    game->shake = 0;

    rand_seed = furi_get_tick() ^ 0xDEADBEEF;

    Player* p = &game->player;
    p->x = (float)(GTF_START_TX * TILE_SIZE + TILE_SIZE / 2);
    p->y = (float)(GTF_START_TY * TILE_SIZE + TILE_SIZE / 2);
    p->dir = DirDown;
    p->car_index = -1;
    p->health = 100;
    gtf_map_focus(p->x, p->y);

    for(int i = 0; i < MAX_CARS; i++) place_car(game, &game->cars[i], false);
    for(int i = 0; i < MAX_NPCS; i++) place_npc(game, &game->npcs[i], false);

    game->tick = 0;
    game->keys_held = 0;
    game->area_name = NULL;
    game->cam_fx = p->x - SCREEN_W / 2;
    game->cam_fy = p->y - SCREEN_H / 2;
    game->camera_x = (int)game->cam_fx;
    game->camera_y = (int)game->cam_fy;
    game->has_game = true;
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

static void update_npcs(GTFGame* game) {
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(!npc->active) {
            if(game->tick % 20 == 0) place_npc(game, npc, true);
            continue;
        }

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

        // Pedestrians flee when the player is armed and close.
        if(game->player.has_weapon && dist_sq(npc->x, npc->y, game->player.x, game->player.y) < 20 * 20) {
            npc->dir = fabsf(npc->x - game->player.x) > fabsf(npc->y - game->player.y) ?
                           (npc->x > game->player.x ? DirRight : DirLeft) :
                           (npc->y > game->player.y ? DirDown : DirUp);
        }

        if(dist_sq(npc->x, npc->y, game->player.x, game->player.y) >
           DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
            place_npc(game, npc, true);
        }
    }
}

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
        if(car->occupied) continue;

        steer_ai_car(car);

        // Traffic stops for the player standing in front of it.
        float ax = car->x + DIR_DX[car->dir] * 6;
        float ay = car->y + DIR_DY[car->dir] * 6;
        if(!game->player.in_car && dist_sq(ax, ay, game->player.x, game->player.y) < 5 * 5) continue;

        float nx = car->x + DIR_DX[car->dir] * car->speed;
        float ny = car->y + DIR_DY[car->dir] * car->speed;
        if(is_car_lane(gtf_tile_at(nx, ny))) {
            car->x = nx;
            car->y = ny;
        } else {
            car->dir = opposite(car->dir);
        }

        if(dist_sq(car->x, car->y, game->player.x, game->player.y) >
           DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
            place_car(game, car, true);
        }
    }
}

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
           dist_sq(cop->x, cop->y, p->x, p->y) > DESPAWN_DISTANCE * DESPAWN_DISTANCE) {
            cop->active = false;
            continue;
        }

        float dx = p->x - cop->x;
        float dy = p->y - cop->y;
        float speed = cop->in_car ? COP_CAR_SPEED : COP_FOOT_SPEED;
        bool (*ok)(TileType) = cop->in_car ? driveable : walkable;

        if(cop->stuck_timer > 0) {
            cop->stuck_timer--;
            if(!try_move(&cop->x, &cop->y, cop->dir, speed, ok)) {
                cop->dir = (Direction)rand_range(0, 3);
            }
        } else {
            Direction primary = fabsf(dx) > fabsf(dy) ? (dx > 0 ? DirRight : DirLeft) :
                                                        (dy > 0 ? DirDown : DirUp);
            Direction secondary = fabsf(dx) > fabsf(dy) ? (dy > 0 ? DirDown : DirUp) :
                                                          (dx > 0 ? DirRight : DirLeft);
            if(try_move(&cop->x, &cop->y, primary, speed, ok)) {
                cop->dir = primary;
            } else if(try_move(&cop->x, &cop->y, secondary, speed, ok)) {
                cop->dir = secondary;
            } else {
                cop->dir = (Direction)rand_range(0, 3);
                cop->stuck_timer = rand_range(10, 30);
            }
        }

        // Busted when caught on foot or sitting in a stopped car.
        if(dist_sq(cop->x, cop->y, p->x, p->y) < 7 * 7 && (!p->in_car || p->car_speed < 0.5f)) {
            game->state = GameStateBusted;
            return;
        }

        if(p->wanted_level >= 4 && (game->tick + i * 7) % 30 == 0) {
            for(int b = 0; b < MAX_BULLETS; b++) {
                Bullet* bl = &game->bullets[b];
                if(bl->active) continue;
                bl->active = true;
                bl->x = cop->x;
                bl->y = cop->y;
                bl->dir = fabsf(dx) > fabsf(dy) ? (dx > 0 ? DirRight : DirLeft) :
                                                  (dy > 0 ? DirDown : DirUp);
                bl->from_player = false;
                break;
            }
        }
    }
}

static void update_bullets(GTFGame* game) {
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(!b->active) continue;

        b->x += DIR_DX[b->dir] * BULLET_SPEED;
        b->y += DIR_DY[b->dir] * BULLET_SPEED;

        TileType t = gtf_tile_at(b->x, b->y);
        if(t == TileBuilding || t == TileWater ||
           dist_sq(b->x, b->y, game->player.x, game->player.y) > 120 * 120) {
            if(t == TileBuilding) spawn_sparks(game, b->x, b->y);
            b->active = false;
            continue;
        }

        if(b->from_player) {
            for(int n = 0; n < MAX_NPCS && b->active; n++) {
                NPC* npc = &game->npcs[n];
                if(!npc->active) continue;
                if(check_collision(b->x - 1, b->y - 1, 2, 2, npc->x - 2, npc->y - 3, 4, 6)) {
                    spawn_particle(game, ParticleSplat, npc->x, npc->y, 0, 0, 150);
                    npc->active = false;
                    b->active = false;
                    game->player.score += 10;
                    bump_wanted(game, 1);
                }
            }
            for(int c = 0; c < MAX_COPS && b->active; c++) {
                Cop* cop = &game->cops[c];
                if(!cop->active) continue;
                if(check_collision(b->x - 1, b->y - 1, 2, 2, cop->x - 3, cop->y - 3, 6, 6)) {
                    if(cop->in_car) {
                        spawn_sparks(game, cop->x, cop->y);
                    } else {
                        spawn_particle(game, ParticleSplat, cop->x, cop->y, 0, 0, 150);
                    }
                    cop->active = false;
                    b->active = false;
                    game->player.score += 50;
                    bump_wanted(game, 1);
                }
            }
        } else if(!game->player.in_car) {
            if(check_collision(b->x - 1, b->y - 1, 2, 2, game->player.x - 2, game->player.y - 3, 4, 6)) {
                game->player.health -= 20;
                game->shake = 6;
                spawn_sparks(game, b->x, b->y);
                b->active = false;
                if(game->player.health <= 0) {
                    game->state = GameStateDead;
                }
            }
        }
    }
}

static void update_wanted(GTFGame* game) {
    if(game->player.wanted_level > 0 && --game->player.wanted_timer <= 0) {
        game->player.wanted_level--;
        if(game->player.wanted_level > 0) game->player.wanted_timer = WANTED_DECAY_TICKS;
    }
}

static int nearest_free_car(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(car->active && !car->occupied &&
           dist_sq(game->player.x, game->player.y, car->x, car->y) < 10 * 10) {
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
    p->score += 5;
    if(p->wanted_level < 1) bump_wanted(game, 1);
}

static void exit_car(GTFGame* game) {
    Player* p = &game->player;
    Car* car = &game->cars[p->car_index];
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

static void try_shoot(GTFGame* game) {
    if(!game->player.has_weapon || game->player.ammo <= 0) return;
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(b->active) continue;
        b->active = true;
        b->x = game->player.x;
        b->y = game->player.y;
        b->dir = game->player.dir;
        b->from_player = true;
        spawn_particle(
            game, ParticleFlash, game->player.x + DIR_DX[b->dir] * 5,
            game->player.y + DIR_DY[b->dir] * 5, 0, 0, 2);
        if(--game->player.ammo == 0) game->player.has_weapon = false;
        break;
    }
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
        if(dist_sq(p->x, p->y, wx, wy) < 6 * 6) {
            p->has_weapon = true;
            p->ammo += 20;
            if(p->ammo > 99) p->ammo = 99;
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
    if(key < 0) {
        p->car_speed -= CAR_FRICTION;
    } else if((Direction)key == p->dir) {
        p->car_speed += CAR_ACCEL;
    } else if((Direction)key == opposite(p->dir)) {
        if(p->car_speed > 1.5f && game->tick % 2 == 0) {
            spawn_particle(
                game, ParticleSmoke, car->x - DIR_DX[p->dir] * 6, car->y - DIR_DY[p->dir] * 6,
                (float)rand_range(-3, 3) / 10.0f, (float)rand_range(-3, 3) / 10.0f, 10);
        }
        p->car_speed -= CAR_BRAKE;
        if(p->car_speed <= 0) {
            p->dir = (Direction)key;
            p->car_speed = CAR_ACCEL;
        }
    } else {
        p->dir = (Direction)key;
        if(p->car_speed < 1.0f) p->car_speed = 1.0f;
    }
    if(p->car_speed < 0) p->car_speed = 0;
    if(p->car_speed > CAR_MAX_SPEED) p->car_speed = CAR_MAX_SPEED;

    car->dir = p->dir;
    if(p->car_speed > 0) {
        float before_x = car->x, before_y = car->y;
        try_move(&car->x, &car->y, car->dir, p->car_speed, driveable);
        if(car->x == before_x && car->y == before_y) {
            if(p->car_speed >= 2.0f) {
                game->shake = 5;
                spawn_sparks(game, car->x + DIR_DX[car->dir] * 6, car->y + DIR_DY[car->dir] * 6);
            }
            p->car_speed = 0;
        }
    }
    p->x = car->x;
    p->y = car->y;

    if(p->car_speed >= 1.0f) {
        for(int n = 0; n < MAX_NPCS; n++) {
            NPC* npc = &game->npcs[n];
            if(!npc->active) continue;
            if(check_collision(car->x - 3, car->y - 3, 6, 6, npc->x - 2, npc->y - 3, 4, 6)) {
                spawn_particle(game, ParticleSplat, npc->x, npc->y, 0, 0, 150);
                game->shake = 3;
                npc->active = false;
                p->score += 15;
                bump_wanted(game, 1);
            }
        }
    }
}

void gtf_game_tick(GTFGame* game) {
    game->tick++;
    if(game->state != GameStatePlaying) return;

    update_player(game);
    gtf_map_focus(game->player.x, game->player.y);
    update_npcs(game);
    update_car_ai(game);
    update_wanted(game);
    spawn_cops_for_wanted(game);
    update_cops(game);
    update_bullets(game);
    pickup_items(game);
    update_particles(game);
    update_area_name(game);
    update_camera(game);
}

int gtf_menu_options(GTFGame* game, const char** labels) {
    int n = 0;
    if(game->has_game) labels[n++] = "Resume";
    labels[n++] = "New Game";
    labels[n++] = "Quit";
    return n;
}

static void handle_menu(GTFGame* game, InputKey key) {
    const char* labels[3];
    int n = gtf_menu_options(game, labels);
    switch(key) {
    case InputKeyUp:
        if(game->menu_selection > 0) game->menu_selection--;
        break;
    case InputKeyDown:
        if(game->menu_selection < n - 1) game->menu_selection++;
        break;
    case InputKeyOk:
        if(strcmp(labels[game->menu_selection], "Resume") == 0) {
            game->keys_held = 0;
            game->state = GameStatePlaying;
        } else if(strcmp(labels[game->menu_selection], "New Game") == 0) {
            new_game(game);
        } else {
            game->running = false;
        }
        break;
    case InputKeyBack:
        game->running = false;
        break;
    default:
        break;
    }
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

void gtf_game_handle_input(GTFGame* game, InputEvent* input) {
    int dir = key_to_dir(input->key);

    if(game->state == GameStatePlaying && dir >= 0) {
        if(input->type == InputTypePress) {
            game->keys_held |= (uint8_t)(1 << dir);
            game->last_key_dir = (Direction)dir;
        } else if(input->type == InputTypeRelease) {
            game->keys_held &= (uint8_t)~(1 << dir);
        }
        return;
    }

    if(input->type != InputTypePress && input->type != InputTypeRepeat) return;

    if(game->state == GameStateNoMap) {
        if(input->key == InputKeyBack || input->key == InputKeyOk) game->running = false;
        return;
    }

    if(game->state == GameStateTitle) {
        if(input->type != InputTypePress) return;
        if(input->key == InputKeyBack) {
            game->running = false;
        } else if(input->key == InputKeyOk) {
            game->menu_selection = 0;
            game->state = GameStateMenu;
        }
        return;
    }

    if(game->state == GameStateMenu) {
        handle_menu(game, input->key);
        return;
    }

    if(game->state == GameStateDead || game->state == GameStateBusted) {
        if(input->type == InputTypePress && (input->key == InputKeyOk || input->key == InputKeyBack)) {
            game->has_game = false;
            game->menu_selection = 0;
            game->state = GameStateMenu;
        }
        return;
    }

    if(input->type != InputTypePress) return;

    if(input->key == InputKeyOk) {
        if(game->player.in_car) {
            exit_car(game);
        } else {
            int car = nearest_free_car(game);
            if(car >= 0) {
                enter_car(game, car);
            } else {
                try_shoot(game);
            }
        }
    } else if(input->key == InputKeyBack) {
        if(game->player.in_car) {
            exit_car(game);
        } else {
            game->menu_selection = 0;
            game->state = GameStateMenu;
        }
    }
}
