#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gtf_map_data.h"
#include "gtf_cars.h"

#define SCREEN_W 128
#define SCREEN_H 64
#define TICKS_PER_SECOND 20

#define TILE_SIZE 8

#define MAP_TILES_W GTF_MAP_TILES_W
#define MAP_TILES_H GTF_MAP_TILES_H
#define MAP_W (MAP_TILES_W * TILE_SIZE)
#define MAP_H (MAP_TILES_H * TILE_SIZE)

#define MAX_NPCS 10
#define MAX_COPS 4
#define MAX_CARS 8
#define MAX_BULLETS 12
#define MAX_PARTICLES 24
#define GTF_CAR_TYPES GTF_CAR_MODEL_COUNT
#define MAX_GARAGE 6

#define PLAYER_WALK_SPEED 1.0f
#define CAR_BRAKE 0.4f
#define CAR_FRICTION 0.05f
#define COP_FOOT_SPEED 0.8f
#define COP_CAR_SPEED 2.2f
#define NPC_SPEED 0.5f
#define NPC_FLEE_SPEED 1.3f
#define BULLET_SPEED 4.0f
#define SHELL_SPEED 3.0f
#define HELI_SPEED 1.6f
#define TANK_SPEED 1.2f

#define WANTED_DECAY_TICKS 300
#define WEAPON_RESPAWN_TICKS 600
#define DESPAWN_DISTANCE 200
#define LOADING_SILENT_MS 3500

typedef enum {
    GameStateLoading,
    GameStateTitle,
    GameStateMenu,
    GameStatePlaying,
    GameStateDead,
    GameStateBusted,
    GameStateNoMap,
    GameStateBriefing,
    GameStateMissionPassed,
    GameStateMissionFailed,
    GameStateStoryEnd,
    GameStateShop,
    GameStateMap,
    GameStateRealty,
    GameStateHouse,
    GameStateDealer,
} GameState;

typedef enum {
    WeaponNone,
    WeaponPistol,
    WeaponSMG,
    WeaponShotgun,
    WeaponRocket,
    WEAPON_COUNT,
} WeaponType;

// Values must match SHOP_TYPES in tools/gen_berlin_map.py.
typedef enum {
    ShopGun,
    ShopFood,
    ShopSpray,
    ShopHospital,
    ShopPolice,
    ShopSafe,
    ShopRealty,
    ShopDealer,
    SHOP_TYPE_COUNT,
} ShopType;

typedef enum {
    ModeClassic,
    ModeStory,
} GameMode;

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
    int money;
    int armor;
    WeaponType weapon;
    uint8_t ammo[WEAPON_COUNT];
    uint8_t fire_cooldown;
    uint16_t anim;
} Player;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool occupied;
    float speed;
    uint8_t type;
    bool owned; // the player's own car: driving it is not a crime
} Car;

typedef enum {
    ParticleFlash,
    ParticleSpark,
    ParticleSplat,
    ParticleSmoke,
    ParticleExplosion,
} ParticleType;

typedef struct {
    float x, y;
    float vx, vy;
    ParticleType type;
    uint8_t ttl;
} Particle;

typedef enum {
    NpcWalk,
    NpcFlee,
} NpcState;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    int walk_timer;
    NpcState state;
    int flee_timer;
    float threat_x, threat_y;
    uint8_t hp;
    bool is_target;
} NPC;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    bool in_car;
    int stuck_timer;
} Cop;

typedef enum {
    BulletNormal,
    BulletAir, // fired from above, not stopped by buildings
    BulletShell, // explodes on impact
} BulletKind;

typedef struct {
    float x, y;
    float vx, vy;
    bool active;
    bool from_player;
    BulletKind kind;
    uint8_t ttl;
    uint8_t damage;
} Bullet;

typedef struct {
    float x, y;
    float vx, vy;
    bool active;
    int hp;
    int fire_timer;
} Heli;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    int hp;
    int fire_timer;
    int stuck_timer;
    float aim_x, aim_y;
} Tank;

typedef struct {
    uint8_t mission;
    uint8_t step;
    uint8_t page;
    uint8_t saved;
    int32_t timer;
    bool target_spawned;
    uint8_t kills;
    uint8_t downed; // helicopter and tank destroyed during the current step
    const char* fail_reason;
    int reward;
} Story;

typedef struct {
    GameState state;
    GameMode mode;
    Player player;
    Car cars[MAX_CARS];
    NPC npcs[MAX_NPCS];
    Cop cops[MAX_COPS];
    Heli heli;
    Tank tank;
    Bullet bullets[MAX_BULLETS];
    Particle particles[MAX_PARTICLES];
    int weapon_timer[GTF_WEAPON_COUNT];
    Story story;
    const char* area_name;
    const char* message;
    uint16_t message_timer;
    float cam_fx, cam_fy;
    int camera_x, camera_y;
    uint8_t shake;
    uint32_t tick;
    uint16_t loading_ticks;
    uint32_t loading_start;
    uint32_t loading_ms;
    uint8_t tip;
    uint8_t keys_held;
    Direction last_key_dir;
    bool ok_held;
    int shop_open;
    int shop_inside;
    uint8_t shop_sel;
    const char* shop_note;
    int map_x, map_y;
    uint8_t map_filter; // 0 everything, 1..SHOP_TYPE_COUNT one shop type, then houses
    uint8_t house_owned[(GTF_HOUSE_COUNT + 7) / 8];
    uint8_t garage[GTF_HOUSE_COUNT][MAX_GARAGE]; // 0 empty, otherwise car type + 1
    int realty_sel;
    bool realty_confirm;
    const char* realty_note;
    int house_open;
    int house_inside;
    uint8_t house_sel;
    const char* house_note;
    int dealer_sel;
    const char* dealer_note;
    int menu_selection;
    bool has_game;
    bool running;
    FuriMutex* mutex;
} GTFGame;

void gtf_game_init(GTFGame* game);
void gtf_loading_begin(GTFGame* game);
void gtf_game_tick(GTFGame* game);
void gtf_game_handle_input(GTFGame* game, InputEvent* input);
void gtf_game_draw(GTFGame* game, Canvas* canvas);
int gtf_menu_options(GTFGame* game, const char** labels);

static inline bool gtf_armed(const Player* p) {
    return p->weapon != WeaponNone && p->ammo[p->weapon] > 0;
}

// Shared helpers used by story mode and shops.
void gtf_hurt_player(GTFGame* game, int damage);
bool gtf_spawn_player_car(GTFGame* game, uint8_t type, float x, float y);

void gtf_smoke(GTFGame* game, float x, float y);
void gtf_reset_world(GTFGame* game, float x, float y);
void gtf_place_xy(const char* name, float* x, float* y);
void gtf_set_wanted(GTFGame* game, int level);
void gtf_show_message(GTFGame* game, const char* text);
int gtf_spawn_target(GTFGame* game, float x, float y);
float gtf_dist_sq(float ax, float ay, float bx, float by);
