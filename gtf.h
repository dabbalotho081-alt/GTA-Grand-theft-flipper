#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gtf_map_data.h"

#define SCREEN_W 128
#define SCREEN_H 64

#define TILE_SIZE 8

#define MAP_TILES_W GTF_MAP_TILES_W
#define MAP_TILES_H GTF_MAP_TILES_H
#define MAP_W (MAP_TILES_W * TILE_SIZE)
#define MAP_H (MAP_TILES_H * TILE_SIZE)

#define MAX_NPCS 10
#define MAX_COPS 4
#define MAX_CARS 8
#define MAX_BULLETS 8
#define MAX_PARTICLES 20
#define GTF_CAR_TYPES 4

#define PLAYER_WALK_SPEED 1.0f
#define CAR_MAX_SPEED 3.0f
#define CAR_ACCEL 0.2f
#define CAR_BRAKE 0.4f
#define CAR_FRICTION 0.05f
#define COP_FOOT_SPEED 0.8f
#define COP_CAR_SPEED 2.2f
#define NPC_SPEED 0.5f
#define BULLET_SPEED 4

#define WANTED_DECAY_TICKS 300
#define WEAPON_RESPAWN_TICKS 600
#define DESPAWN_DISTANCE 200

typedef enum {
    GameStateTitle,
    GameStateMenu,
    GameStatePlaying,
    GameStateDead,
    GameStateBusted,
    GameStateNoMap,
} GameState;

typedef enum {
    DirUp,
    DirDown,
    DirLeft,
    DirRight,
} Direction;

// Values must match tools/gen_berlin_map.py.
typedef enum {
    TileBuilding = 0,
    TileRoad = 1,
    TileStreet = 2,
    TileFoot = 3,
    TilePark = 4,
    TileWater = 5,
    TileRunway = 6,
    TileApron = 7,
} TileType;

typedef struct {
    float x, y;
    Direction dir;
    bool in_car;
    int car_index;
    float car_speed;
    int health;
    int wanted_level;
    int wanted_timer;
    int score;
    bool has_weapon;
    int ammo;
    uint16_t anim;
} Player;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool occupied;
    float speed;
    uint8_t type;
} Car;

typedef enum {
    ParticleFlash,
    ParticleSpark,
    ParticleSplat,
    ParticleSmoke,
} ParticleType;

typedef struct {
    float x, y;
    float vx, vy;
    ParticleType type;
    uint8_t ttl;
} Particle;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    int walk_timer;
} NPC;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool in_car;
    int stuck_timer;
} Cop;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool from_player;
} Bullet;

typedef struct {
    GameState state;
    Player player;
    Car cars[MAX_CARS];
    NPC npcs[MAX_NPCS];
    Cop cops[MAX_COPS];
    Bullet bullets[MAX_BULLETS];
    Particle particles[MAX_PARTICLES];
    int weapon_timer[GTF_WEAPON_COUNT];
    const char* area_name;
    float cam_fx, cam_fy;
    int camera_x, camera_y;
    uint8_t shake;
    uint32_t tick;
    uint8_t keys_held;
    Direction last_key_dir;
    int menu_selection;
    bool has_game;
    bool running;
    FuriMutex* mutex;
} GTFGame;

void gtf_game_init(GTFGame* game);
void gtf_game_tick(GTFGame* game);
void gtf_game_handle_input(GTFGame* game, InputEvent* input);
void gtf_game_draw(GTFGame* game, Canvas* canvas);
int gtf_menu_options(GTFGame* game, const char** labels);
