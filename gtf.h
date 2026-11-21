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
#define STATS_ROW_COUNT 21 // lines on the Stats page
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
#define TAP_TICKS 8 // a tapped direction keeps going this long: one real step
#define CONTROLS_TICKS (8 * TICKS_PER_SECOND)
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
    GameStateJobs,
    GameStateStats,
    GameStateSettings,
    GameStateControls,
    GameStateAwards,
    GameStateUBahn,
} GameState;

#define MENU_MAX_ITEMS 10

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
    int8_t health; // 100 new, smoking below 40, burning at 0
    uint8_t fire; // ticks until a burning car explodes
    uint8_t bump; // ticks an AI car waits after being hit
    bool reserved; // a mission car: traffic leaves it alone
    uint8_t radio; // 0 until first driven, then station + 1, or RADIO_OFF
    uint8_t mods; // CAR_MOD_* bits from Lack & Go
} Car;

#define CAR_MOD_ENGINE 1 // +20% top speed
#define CAR_MOD_ARMOR 2 // takes half damage

#define RADIO_OFF 0xFF
#define RAMPAGE_COUNT 6
#define UBAHN_STATIONS 10
#define BRIBE_COUNT 10
#define MAP_FILTER_COUNT (SHOP_TYPE_COUNT + 4) // all, each shop type, houses, U-Bahn, rampages

typedef struct {
    int8_t active; // the rampage running, or -1
    uint16_t timer;
    uint8_t kills;
    uint8_t done; // won this session, one bit each
    uint16_t cooldown; // after a failed one, before a marker starts another
    int16_t x[RAMPAGE_COUNT], y[RAMPAGE_COUNT]; // marker spots, found once you're near (0: not yet)
} Rampage;
#define RADIO_BANNER_TICKS 60

typedef enum {
    ParticleFlash,
    ParticleSpark,
    ParticleSplat,
    ParticleSmoke,
    ParticleExplosion,
    ParticleFire,
    ParticleScorch,
    ParticleWake,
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
    NpcWait, // a taxi fare waiting at the curb
} NpcState;

typedef enum {
    NpcRolePed,
    NpcRoleTarget, // story mission target
    NpcRoleFare, // taxi passenger
    NpcRoleCriminal, // vigilante target
} NpcRole;

typedef struct {
    float x, y;
    Direction dir;
    bool active;
    int walk_timer;
    NpcState state;
    int flee_timer;
    float threat_x, threat_y;
    uint8_t hp;
    NpcRole role;
    uint8_t fire_timer;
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
    int8_t target_car; // car spawned for the current step, or -1
    int16_t pier; // pier a boat step heads for, or -1
    uint16_t base; // counter value when the step began (robberies)
    const char* fail_reason;
    int reward;
} Story;

typedef enum {
    JobNone,
    JobTaxi,
    JobDelivery,
    JobVigilante,
    JobExport,
    JobRace,
    JobGetaway,
    JobSmuggle,
    JOB_COUNT,
} JobType;

typedef struct {
    JobType type;
    uint8_t stage; // taxi and delivery: 0 pick up, 1 drop off
    uint16_t level; // jobs completed this shift
    int32_t timer;
    float tx, ty;
    float trip; // length of the current trip, for the fare
    const char* dest;
    int earned;
    uint8_t want_rarity; // car export: minimum rarity the buyer accepts
    uint8_t checkpoint; // street race
    uint8_t checkpoints;
    uint8_t water; // smuggling: the water body being worked
    bool warned;
} Job;

typedef enum {
    WeatherClear,
    WeatherRain,
    WeatherSnow,
} Weather;

typedef struct {
    uint32_t play_seconds;
    uint32_t walked;
    uint32_t driven;
    uint16_t cars_stolen;
    uint16_t people_wasted;
    uint16_t cops_wasted;
    uint16_t helis_downed;
    uint16_t tanks_destroyed;
    uint16_t cars_blown_up;
    uint16_t taxi_fares;
    uint16_t deliveries;
    uint16_t criminals_caught;
    uint16_t stores_robbed;
    uint16_t times_wasted;
    uint16_t times_busted;
    uint8_t max_wanted;
    int32_t most_money;
} Stats;

typedef struct {
    bool vibration;
    bool music;
    bool weather;
    bool radio; // car radio
    bool intro; // the loading-screen slideshow
} Settings;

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
    bool skip_held; // OK is down on the loading screen
    uint32_t radio_banner; // tick until the station name stops showing
    uint32_t skip_since;
    uint32_t skip_hint_until; // a tap shows how to skip
    bool down_used; // this Down press already acted as OK
    uint32_t down_grace; // ms tick: until then, a late Short or Long from that press is ignored
    uint8_t menu_key; // key + 1 of the last press on a menu screen still held, or 0
    uint8_t carry_key; // key + 1 whose leftovers are ignored after leaving a menu, or 0
    uint32_t carry_grace;
    bool in_menu; // the last input arrived on a menu screen
    Rampage rampage;
    uint16_t cheat_keys; // last eight arrows on the pause menu, two bits each
    uint8_t cheat_count; // arrows typed since the last cheat
    uint32_t awards_seen; // awards already announced
    bool awards_known;
    uint8_t awards_scroll;
    int16_t ubahn_x[UBAHN_STATIONS], ubahn_y[UBAHN_STATIONS]; // station entrances, found once you're near
    int8_t ubahn_inside; // station you're standing at, or -1
    int16_t bribe_x[BRIBE_COUNT], bribe_y[BRIBE_COUNT]; // found once you're near
    uint16_t bribe_timer[BRIBE_COUNT]; // ticks until a used bribe is back
    uint8_t ubahn_from, ubahn_sel;
    const char* ubahn_note;
    const char* cheat_note; // what the last cheat did
    uint32_t cheat_note_until;
    uint8_t pad_held; // direction buttons physically down
    uint8_t tap_ticks[4]; // a tapped direction keeps going this many more ticks
    uint32_t controls_until; // tick until the controls card shows
    bool controls_shown; // once per run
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
    Job job;
    uint8_t jobs_sel;
    const char* jobs_note;
    Weather weather;
    uint32_t weather_timer;
    Stats stats;
    uint8_t stats_scroll;
    Settings settings;
    uint8_t settings_sel;
    uint8_t packages[(GTF_PACKAGE_COUNT + 7) / 8];
    uint32_t robbed_until[GTF_SHOP_COUNT];
    uint32_t last_buzz;
    uint8_t menu_scroll;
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

static inline bool gtf_armed(const Player* p) {
    return p->weapon != WeaponNone && p->ammo[p->weapon] > 0;
}

// Shared helpers used by story mode and shops.
void gtf_hurt_player(GTFGame* game, int damage);
bool gtf_spawn_player_car(GTFGame* game, uint8_t type, float x, float y);

void gtf_smoke(GTFGame* game, float x, float y);
void gtf_panic(GTFGame* game, float x, float y);
int gtf_rand_range(int lo, int hi);
int gtf_spawn_npc(GTFGame* game, float x, float y, int radius, NpcRole role);
int gtf_spawn_parked_car(GTFGame* game, uint8_t model, float x, float y);
void gtf_hand_over_car(GTFGame* game);
void gtf_damage_car(GTFGame* game, int index, int amount);
void gtf_enemy_shot(GTFGame* game, float x, float y);
bool gtf_vehicle_can_enter(uint8_t kind, TileType t);
void gtf_reset_world(GTFGame* game, float x, float y);
void gtf_place_xy(const char* name, float* x, float* y);
void gtf_set_wanted(GTFGame* game, int level);
void gtf_show_message(GTFGame* game, const char* text);
int gtf_spawn_target(GTFGame* game, float x, float y);
float gtf_dist_sq(float ax, float ay, float bx, float by);
