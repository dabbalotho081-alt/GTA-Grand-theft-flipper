#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <stdlib.h>
#include <string.h>

#define SCREEN_W 128
#define SCREEN_H 64

#define MAP_W 256
#define MAP_H 256

#define TILE_SIZE 8

#define MAP_TILES_W (MAP_W / TILE_SIZE)
#define MAP_TILES_H (MAP_H / TILE_SIZE)

#define MAX_NPCS 8
#define MAX_COPS 4
#define MAX_CARS 6
#define MAX_BULLETS 8

#define PLAYER_WALK_SPEED 1
#define PLAYER_RUN_SPEED 2
#define CAR_SPEED 3
#define COP_SPEED 2
#define NPC_SPEED 1
#define BULLET_SPEED 4

#define WANTED_DECAY_TICKS 300
#define COP_SPAWN_DISTANCE 60

typedef enum {
    GameStateMenu,
    GameStatePlaying,
    GameStateDead,
    GameStateBusted,
} GameState;

typedef enum {
    DirUp,
    DirDown,
    DirLeft,
    DirRight,
} Direction;

typedef enum {
    TileRoad,
    TileRoadH,
    TileSidewalk,
    TileBuilding,
    TilePark,
    TileWater,
} TileType;

typedef struct {
    float x, y;
    Direction dir;
    bool in_car;
    int car_index;
    int health;
    int wanted_level;
    int wanted_timer;
    int score;
    bool has_weapon;
    int ammo;
} Player;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool occupied;
    int speed;
    int type;
} Car;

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
    int car_index;
    int chase_timer;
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
    int camera_x, camera_y;
    uint32_t tick;
    int menu_selection;
    bool running;
    FuriMutex* mutex;
} GTFGame;

void gtf_game_init(GTFGame* game);
void gtf_game_tick(GTFGame* game);
void gtf_game_handle_input(GTFGame* game, InputEvent* input);
void gtf_game_draw(GTFGame* game, Canvas* canvas);
