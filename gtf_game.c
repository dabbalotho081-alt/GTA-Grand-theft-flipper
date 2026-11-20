#include "gtf.h"
#include "gtf_map.h"

static uint32_t gtf_rand(uint32_t* seed) {
    *seed = *seed * 1103515245 + 12345;
    return (*seed >> 16) & 0x7FFF;
}

static uint32_t rand_seed = 42;

static void spawn_cars(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        int attempts = 0;
        do {
            car->x = (float)(16 + (int)(gtf_rand(&rand_seed) % (MAP_W - 32)));
            car->y = (float)(16 + (int)(gtf_rand(&rand_seed) % (MAP_H - 32)));
            attempts++;
        } while(!gtf_tile_driveable(gtf_get_tile((int)car->x / TILE_SIZE, (int)car->y / TILE_SIZE)) &&
                attempts < 20);

        car->dir = (Direction)(gtf_rand(&rand_seed) % 4);
        car->active = true;
        car->occupied = false;
        car->speed = 1 + (int)(gtf_rand(&rand_seed) % 2);
        car->type = (int)(gtf_rand(&rand_seed) % 3);
    }
}

static void spawn_npcs(GTFGame* game) {
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        int attempts = 0;
        do {
            npc->x = (float)(16 + (int)(gtf_rand(&rand_seed) % (MAP_W - 32)));
            npc->y = (float)(16 + (int)(gtf_rand(&rand_seed) % (MAP_H - 32)));
            attempts++;
        } while(!gtf_tile_walkable(gtf_get_tile((int)npc->x / TILE_SIZE, (int)npc->y / TILE_SIZE)) &&
                attempts < 20);

        npc->dir = (Direction)(gtf_rand(&rand_seed) % 4);
        npc->active = true;
        npc->walk_timer = (int)(gtf_rand(&rand_seed) % 60) + 20;
    }
}

void gtf_game_init(GTFGame* game) {
    memset(game, 0, sizeof(GTFGame));
    game->state = GameStateMenu;
    game->running = true;
    game->menu_selection = 0;

    // Player starts at a road intersection
    game->player.x = 64.0f;
    game->player.y = 64.0f;
    game->player.dir = DirUp;
    game->player.in_car = false;
    game->player.car_index = -1;
    game->player.health = 100;
    game->player.wanted_level = 0;
    game->player.wanted_timer = 0;
    game->player.score = 0;
    game->player.has_weapon = false;
    game->player.ammo = 0;

    rand_seed = (uint32_t)(uintptr_t)game ^ 0xDEADBEEF;
    spawn_cars(game);
    spawn_npcs(game);

    game->camera_x = (int)game->player.x - SCREEN_W / 2;
    game->camera_y = (int)game->player.y - SCREEN_H / 2;
}

static void update_camera(GTFGame* game) {
    int target_x = (int)game->player.x - SCREEN_W / 2;
    int target_y = (int)game->player.y - SCREEN_H / 2;

    // Smooth camera follow
    game->camera_x += (target_x - game->camera_x) / 3;
    game->camera_y += (target_y - game->camera_y) / 3;

    // Clamp
    if(game->camera_x < 0) game->camera_x = 0;
    if(game->camera_y < 0) game->camera_y = 0;
    if(game->camera_x > MAP_W - SCREEN_W) game->camera_x = MAP_W - SCREEN_W;
    if(game->camera_y > MAP_H - SCREEN_H) game->camera_y = MAP_H - SCREEN_H;
}

static bool check_collision(float x1, float y1, float w1, float h1, float x2, float y2, float w2, float h2) {
    return x1 < x2 + w2 && x1 + w1 > x2 && y1 < y2 + h2 && y1 + h1 > y2;
}

static void update_npcs(GTFGame* game) {
    for(int i = 0; i < MAX_NPCS; i++) {
        NPC* npc = &game->npcs[i];
        if(!npc->active) continue;

        npc->walk_timer--;
        if(npc->walk_timer <= 0) {
            npc->dir = (Direction)(gtf_rand(&rand_seed) % 4);
            npc->walk_timer = (int)(gtf_rand(&rand_seed) % 80) + 30;
        }

        float nx = npc->x, ny = npc->y;
        switch(npc->dir) {
        case DirUp: ny -= NPC_SPEED; break;
        case DirDown: ny += NPC_SPEED; break;
        case DirLeft: nx -= NPC_SPEED; break;
        case DirRight: nx += NPC_SPEED; break;
        }

        TileType t = gtf_get_tile((int)nx / TILE_SIZE, (int)ny / TILE_SIZE);
        if(gtf_tile_walkable(t)) {
            npc->x = nx;
            npc->y = ny;
        } else {
            npc->dir = (Direction)(gtf_rand(&rand_seed) % 4);
        }

        // Respawn far-away NPCs near the player
        float dx = npc->x - game->player.x;
        float dy = npc->y - game->player.y;
        if(dx * dx + dy * dy > 150 * 150) {
            int angle_idx = (int)(gtf_rand(&rand_seed) % 4);
            float offsets[][2] = {{0, -60}, {0, 60}, {-60, 0}, {60, 0}};
            npc->x = game->player.x + offsets[angle_idx][0] + (float)((int)(gtf_rand(&rand_seed) % 20) - 10);
            npc->y = game->player.y + offsets[angle_idx][1] + (float)((int)(gtf_rand(&rand_seed) % 20) - 10);
            if(!gtf_tile_walkable(gtf_get_tile((int)npc->x / TILE_SIZE, (int)npc->y / TILE_SIZE))) {
                npc->x = game->player.x;
                npc->y = game->player.y + 40;
            }
        }
    }
}

static void update_car_ai(GTFGame* game) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* car = &game->cars[i];
        if(!car->active || car->occupied) continue;

        float nx = car->x, ny = car->y;
        switch(car->dir) {
        case DirUp: ny -= car->speed; break;
        case DirDown: ny += car->speed; break;
        case DirLeft: nx -= car->speed; break;
        case DirRight: nx += car->speed; break;
        }

        TileType t = gtf_get_tile((int)nx / TILE_SIZE, (int)ny / TILE_SIZE);
        if(gtf_tile_driveable(t)) {
            car->x = nx;
            car->y = ny;
        } else {
            // Turn at dead ends
            car->dir = (Direction)((car->dir + 1 + (int)(gtf_rand(&rand_seed) % 2)) % 4);
        }

        // Respawn distant cars
        float dx = car->x - game->player.x;
        float dy = car->y - game->player.y;
        if(dx * dx + dy * dy > 150 * 150) {
            int side = (int)(gtf_rand(&rand_seed) % 4);
            float offsets[][2] = {{0, -70}, {0, 70}, {-70, 0}, {70, 0}};
            car->x = game->player.x + offsets[side][0];
            car->y = game->player.y + offsets[side][1];
            car->dir = (Direction)(gtf_rand(&rand_seed) % 4);
        }
    }
}

static void spawn_cops_for_wanted(GTFGame* game) {
    if(game->player.wanted_level <= 0) return;

    int active_cops = 0;
    for(int i = 0; i < MAX_COPS; i++) {
        if(game->cops[i].active) active_cops++;
    }

    int desired = game->player.wanted_level;
    if(desired > MAX_COPS) desired = MAX_COPS;

    for(int i = 0; i < MAX_COPS && active_cops < desired; i++) {
        Cop* cop = &game->cops[i];
        if(cop->active) continue;

        int side = (int)(gtf_rand(&rand_seed) % 4);
        float offsets[][2] = {{0, -COP_SPAWN_DISTANCE}, {0, COP_SPAWN_DISTANCE},
                              {-COP_SPAWN_DISTANCE, 0}, {COP_SPAWN_DISTANCE, 0}};
        cop->x = game->player.x + offsets[side][0];
        cop->y = game->player.y + offsets[side][1];
        cop->active = true;
        cop->in_car = (game->player.wanted_level >= 3);
        cop->car_index = -1;
        cop->chase_timer = 0;
        active_cops++;
    }
}

static void update_cops(GTFGame* game) {
    for(int i = 0; i < MAX_COPS; i++) {
        Cop* cop = &game->cops[i];
        if(!cop->active) continue;

        if(game->player.wanted_level <= 0) {
            cop->active = false;
            continue;
        }

        // Chase player
        float dx = game->player.x - cop->x;
        float dy = game->player.y - cop->y;
        int speed = cop->in_car ? COP_SPEED + 1 : COP_SPEED;

        float nx = cop->x, ny = cop->y;
        if(dx > 2) { nx += speed; cop->dir = DirRight; }
        else if(dx < -2) { nx -= speed; cop->dir = DirLeft; }
        else if(dy > 2) { ny += speed; cop->dir = DirDown; }
        else if(dy < -2) { ny -= speed; cop->dir = DirUp; }

        TileType t = gtf_get_tile((int)nx / TILE_SIZE, (int)ny / TILE_SIZE);
        if(cop->in_car ? gtf_tile_driveable(t) : gtf_tile_walkable(t)) {
            cop->x = nx;
            cop->y = ny;
        }

        // Catch player
        float dist_sq = dx * dx + dy * dy;
        if(dist_sq < 6 * 6) {
            if(!game->player.in_car) {
                game->state = GameStateBusted;
                return;
            }
        }

        // Cop shoots at higher wanted levels
        if(game->player.wanted_level >= 4 && game->tick % 30 == 0) {
            for(int b = 0; b < MAX_BULLETS; b++) {
                if(!game->bullets[b].active) {
                    game->bullets[b].active = true;
                    game->bullets[b].x = cop->x;
                    game->bullets[b].y = cop->y;
                    game->bullets[b].dir = cop->dir;
                    game->bullets[b].from_player = false;
                    break;
                }
            }
        }
    }
}

static void update_bullets(GTFGame* game) {
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &game->bullets[i];
        if(!b->active) continue;

        switch(b->dir) {
        case DirUp: b->y -= BULLET_SPEED; break;
        case DirDown: b->y += BULLET_SPEED; break;
        case DirLeft: b->x -= BULLET_SPEED; break;
        case DirRight: b->x += BULLET_SPEED; break;
        }

        // Out of map
        if(b->x < 0 || b->x >= MAP_W || b->y < 0 || b->y >= MAP_H) {
            b->active = false;
            continue;
        }

        // Hit building
        TileType t = gtf_get_tile((int)b->x / TILE_SIZE, (int)b->y / TILE_SIZE);
        if(t == TileBuilding || t == TileWater) {
            b->active = false;
            continue;
        }

        if(b->from_player) {
            // Hit NPC
            for(int n = 0; n < MAX_NPCS; n++) {
                NPC* npc = &game->npcs[n];
                if(!npc->active) continue;
                if(check_collision(b->x - 1, b->y - 1, 2, 2, npc->x - 2, npc->y - 3, 4, 6)) {
                    npc->active = false;
                    b->active = false;
                    game->player.score += 10;
                    game->player.wanted_level++;
                    if(game->player.wanted_level > 5) game->player.wanted_level = 5;
                    game->player.wanted_timer = WANTED_DECAY_TICKS;
                    // Respawn NPC later
                    npc->walk_timer = 60;
                    npc->active = true;
                    npc->x = game->player.x + (float)((int)(gtf_rand(&rand_seed) % 100) - 50);
                    npc->y = game->player.y + (float)((int)(gtf_rand(&rand_seed) % 100) - 50);
                    break;
                }
            }
            // Hit cop
            for(int c = 0; c < MAX_COPS; c++) {
                Cop* cop = &game->cops[c];
                if(!cop->active) continue;
                if(check_collision(b->x - 1, b->y - 1, 2, 2, cop->x - 2, cop->y - 3, 4, 6)) {
                    cop->active = false;
                    b->active = false;
                    game->player.score += 50;
                    game->player.wanted_level++;
                    if(game->player.wanted_level > 5) game->player.wanted_level = 5;
                    game->player.wanted_timer = WANTED_DECAY_TICKS;
                    break;
                }
            }
        } else {
            // Cop bullet hits player
            if(!game->player.in_car) {
                if(check_collision(b->x - 1, b->y - 1, 2, 2,
                                   game->player.x - 2, game->player.y - 3, 4, 6)) {
                    game->player.health -= 20;
                    b->active = false;
                    if(game->player.health <= 0) {
                        game->state = GameStateDead;
                    }
                }
            }
        }
    }
}

static void update_wanted(GTFGame* game) {
    if(game->player.wanted_level > 0) {
        game->player.wanted_timer--;
        if(game->player.wanted_timer <= 0) {
            game->player.wanted_level--;
            if(game->player.wanted_level > 0) {
                game->player.wanted_timer = WANTED_DECAY_TICKS;
            }
        }
    }
}

static void try_enter_exit_car(GTFGame* game) {
    if(game->player.in_car) {
        // Exit car
        Car* car = &game->cars[game->player.car_index];
        car->occupied = false;
        game->player.in_car = false;
        // Place player beside car
        game->player.x = car->x + 6;
        game->player.y = car->y;
        game->player.car_index = -1;
    } else {
        // Try to enter nearest car
        for(int i = 0; i < MAX_CARS; i++) {
            Car* car = &game->cars[i];
            if(!car->active || car->occupied) continue;
            float dx = game->player.x - car->x;
            float dy = game->player.y - car->y;
            if(dx * dx + dy * dy < 10 * 10) {
                game->player.in_car = true;
                game->player.car_index = i;
                car->occupied = true;
                game->player.score += 5;
                // Stealing a car raises wanted level
                if(game->player.wanted_level < 1) {
                    game->player.wanted_level = 1;
                    game->player.wanted_timer = WANTED_DECAY_TICKS;
                }
                break;
            }
        }
    }
}

static void try_shoot(GTFGame* game) {
    if(!game->player.has_weapon || game->player.ammo <= 0) return;

    for(int i = 0; i < MAX_BULLETS; i++) {
        if(!game->bullets[i].active) {
            game->bullets[i].active = true;
            game->bullets[i].x = game->player.x;
            game->bullets[i].y = game->player.y;
            game->bullets[i].dir = game->player.dir;
            game->bullets[i].from_player = true;
            game->player.ammo--;
            break;
        }
    }
}

static void pickup_items(GTFGame* game) {
    // Weapon pickup: near certain tile coordinates
    if(!game->player.has_weapon) {
        int tx = (int)game->player.x / TILE_SIZE;
        int ty = (int)game->player.y / TILE_SIZE;
        // Weapon spawns at specific sidewalk corners
        if(((tx % 12 == 3) && (ty % 12 == 3)) ||
           ((tx % 16 == 7) && (ty % 16 == 7))) {
            game->player.has_weapon = true;
            game->player.ammo = 20;
        }
    }

    // Health pickup at park tiles
    TileType t = gtf_get_tile((int)game->player.x / TILE_SIZE, (int)game->player.y / TILE_SIZE);
    if(t == TilePark && game->player.health < 100) {
        if(game->tick % 30 == 0) {
            game->player.health += 5;
            if(game->player.health > 100) game->player.health = 100;
        }
    }
}

void gtf_game_tick(GTFGame* game) {
    if(game->state != GameStatePlaying) return;

    game->tick++;

    // Player in car: move with the car
    if(game->player.in_car && game->player.car_index >= 0) {
        Car* car = &game->cars[game->player.car_index];
        car->dir = game->player.dir;

        float nx = car->x, ny = car->y;
        switch(car->dir) {
        case DirUp: ny -= CAR_SPEED; break;
        case DirDown: ny += CAR_SPEED; break;
        case DirLeft: nx -= CAR_SPEED; break;
        case DirRight: nx += CAR_SPEED; break;
        }

        TileType t = gtf_get_tile((int)nx / TILE_SIZE, (int)ny / TILE_SIZE);
        if(gtf_tile_driveable(t)) {
            car->x = nx;
            car->y = ny;
            game->player.x = car->x;
            game->player.y = car->y;

            // Run over NPCs
            for(int n = 0; n < MAX_NPCS; n++) {
                NPC* npc = &game->npcs[n];
                if(!npc->active) continue;
                if(check_collision(car->x - 3, car->y - 4, 6, 8,
                                   npc->x - 2, npc->y - 3, 4, 6)) {
                    game->player.score += 15;
                    game->player.wanted_level++;
                    if(game->player.wanted_level > 5) game->player.wanted_level = 5;
                    game->player.wanted_timer = WANTED_DECAY_TICKS;
                    npc->x = game->player.x + (float)((int)(gtf_rand(&rand_seed) % 120) - 60);
                    npc->y = game->player.y + (float)((int)(gtf_rand(&rand_seed) % 120) - 60);
                }
            }
        }
    }

    update_npcs(game);
    update_car_ai(game);
    update_wanted(game);
    spawn_cops_for_wanted(game);
    update_cops(game);
    update_bullets(game);
    pickup_items(game);
    update_camera(game);
}

void gtf_game_handle_input(GTFGame* game, InputEvent* input) {
    if(input->type != InputTypePress && input->type != InputTypeRepeat) return;

    if(game->state == GameStateMenu) {
        switch(input->key) {
        case InputKeyUp:
            if(game->menu_selection > 0) game->menu_selection--;
            break;
        case InputKeyDown:
            if(game->menu_selection < 1) game->menu_selection++;
            break;
        case InputKeyOk:
            if(game->menu_selection == 0) {
                gtf_game_init(game);
                game->state = GameStatePlaying;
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
        return;
    }

    if(game->state == GameStateDead || game->state == GameStateBusted) {
        if(input->key == InputKeyOk || input->key == InputKeyBack) {
            game->state = GameStateMenu;
        }
        return;
    }

    // Playing state
    switch(input->key) {
    case InputKeyUp:
        game->player.dir = DirUp;
        if(!game->player.in_car) {
            float ny = game->player.y - PLAYER_WALK_SPEED;
            if(gtf_tile_walkable(gtf_get_tile((int)game->player.x / TILE_SIZE, (int)ny / TILE_SIZE))) {
                game->player.y = ny;
            }
        }
        break;
    case InputKeyDown:
        game->player.dir = DirDown;
        if(!game->player.in_car) {
            float ny = game->player.y + PLAYER_WALK_SPEED;
            if(gtf_tile_walkable(gtf_get_tile((int)game->player.x / TILE_SIZE, (int)ny / TILE_SIZE))) {
                game->player.y = ny;
            }
        }
        break;
    case InputKeyLeft:
        game->player.dir = DirLeft;
        if(!game->player.in_car) {
            float nx = game->player.x - PLAYER_WALK_SPEED;
            if(gtf_tile_walkable(gtf_get_tile((int)nx / TILE_SIZE, (int)game->player.y / TILE_SIZE))) {
                game->player.x = nx;
            }
        }
        break;
    case InputKeyRight:
        game->player.dir = DirRight;
        if(!game->player.in_car) {
            float nx = game->player.x + PLAYER_WALK_SPEED;
            if(gtf_tile_walkable(gtf_get_tile((int)nx / TILE_SIZE, (int)game->player.y / TILE_SIZE))) {
                game->player.x = nx;
            }
        }
        break;
    case InputKeyOk:
        if(game->player.in_car || !game->player.has_weapon) {
            try_enter_exit_car(game);
        } else {
            try_shoot(game);
        }
        break;
    case InputKeyBack:
        if(game->player.in_car) {
            try_enter_exit_car(game);
        } else {
            game->state = GameStateMenu;
        }
        break;
    default:
        break;
    }
}
