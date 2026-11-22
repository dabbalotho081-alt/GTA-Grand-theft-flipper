// GTF for PC: a top-down crime game in Berlin, built for Windows and the web.
// The engine has no C library dependency: the same code runs natively and in WebAssembly.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../gtf_map_data.h"
#include "../../gtf_cars.h"

// --- Screen and world ------------------------------------------------------------------------

#define SW 480
#define SH 270
#define TILE 48 // world units per map tile (14 m of Berlin: about true scale next to the cars)
// The PC map (pc/data, from pc/tools/gen_city.py) has twice the detail of the Flipper one: about
// 14 m of real Berlin per tile. Places in gtf_map_data.c are Flipper tiles, so they're doubled.
#define MAP_W 3328
#define MAP_H 2752
#define MAP_CHUNK 32
#define PLACE_K 2
#define PTX(p) ((p).tx * PLACE_K + PLACE_K / 2)
#define PTY(p) ((p).ty * PLACE_K + PLACE_K / 2)
#define METRES_PER_TILE 14.1f
#define HEIGHT_UNITS_PER_M 4.8f // three times the old 1.6, like the rest of the city
#define UNIT_M (METRES_PER_TILE / TILE) // metres per world unit
#define WORLD_W (MAP_W * TILE)
#define WORLD_H (MAP_H * TILE)

enum { T_BUILDING, T_ROAD, T_STREET, T_FOOT, T_PARK, T_WATER, T_RUNWAY, T_APRON, T_RAIL, T_LOT, T_FOREST, T_SAND };
#define TILE_TYPES 12

// --- Platform interface --------------------------------------------------------------------------

enum {
    KEY_UP = 1 << 0,
    KEY_DOWN = 1 << 1,
    KEY_LEFT = 1 << 2,
    KEY_RIGHT = 1 << 3,
    KEY_FIRE = 1 << 4, // Space / Ctrl
    KEY_ENTER = 1 << 5, // E / F / Enter: get in or out, confirm
    KEY_BACK = 1 << 6, // Esc: pause / back
    KEY_WEAPON = 1 << 7, // Q / Tab: next weapon
    KEY_RADIO = 1 << 8, // R: next station
    KEY_MAP = 1 << 9, // M: city map
    KEY_BRAKE = 1 << 10, // Shift: handbrake / sprint
};

void game_init(uint32_t seed);
void game_frame(float dt, uint32_t keys); // keys: KEY_* held this frame; draws through gpu.h
void game_audio(int16_t* out, int frames, int rate); // mono samples
bool game_wants_quit(void);
void game_mouse(float dx); // horizontal mouse movement in pixels

// Provided by each platform (in the browser, by JavaScript).
#ifdef GTF_WEB
#define PLAT_IMPORT(name) __attribute__((import_module("env"), import_name(name)))
#else
#define PLAT_IMPORT(name)
#endif
PLAT_IMPORT("plat_save") void plat_save(const void* data, int size);
PLAT_IMPORT("plat_load") int plat_load(void* data, int size); // bytes read, 0 if none

// --- Small helpers (no libc) -----------------------------------------------------------------------

typedef struct {
    float x, y;
} V2;

float m_sqrt(float x);
float m_sin(float a);
float m_cos(float a);
float m_atan2(float y, float x);
float m_abs(float x);
float m_clamp(float v, float lo, float hi);
float m_wrap_angle(float a); // to -pi..pi
uint32_t rng(void);
float rngf(void); // 0..1
int rng_range(int lo, int hi); // inclusive
void rng_seed(uint32_t s);
void mem_set(void* d, int v, size_t n);
void mem_copy(void* d, const void* s, size_t n);
int str_len(const char* s);
bool str_eq(const char* a, const char* b);
char* fmt_int(char* buf, long v); // writes digits, returns end
char* fmt_money(char* buf, long v); // "$12,345"
char* str_cat(char* dst, const char* s); // appends, returns end

#define PI 3.14159265f

// --- Map -----------------------------------------------------------------------------------------------

bool map_load(void);
uint8_t map_tile(int tx, int ty);
static inline uint8_t map_at(float x, float y) {
    if(x < 0 || y < 0) return T_WATER;
    return map_tile((int)x / TILE, (int)y / TILE);
}
static inline bool tile_drivable(uint8_t t) {
    return t == T_ROAD || t == T_STREET || t == T_FOOT || t == T_RUNWAY || t == T_APRON || t == T_RAIL || t == T_LOT ||
           t == T_SAND || t == T_PARK;
}
static inline bool tile_walkable(uint8_t t) {
    return tile_drivable(t) || t == T_FOREST;
}
float building_metres(int tx, int ty); // real height of the building on a tile, 0 if none
// Building looks: style = facade colour (bits 0-4, palette.h) and material (5-7, MAT_*);
// roof = roof colour (bits 0-3) and shape (4-6, ROOF_*).
uint8_t tile_style(int tx, int ty);
bool roof_samples(int tx, int ty, float out[9]); // real roof heights (m), 3x3 north to south; false if none
bool roof_photo(int tx, int ty, float rgb[3]); // real roof colour from the aerial photos; false if none
uint8_t tile_roof(int tx, int ty);
enum { FM_PLASTER, FM_BRICK, FM_GLASS, FM_PANEL, FM_INDUSTRIAL, FM_STONE };
enum { ROOF_FLAT, ROOF_GABLED, ROOF_HIPPED, ROOF_PYRAMID, ROOF_DOME };
// Street furniture: trees (bits 0-1, how many), a feature (bits 2-5, FEAT_*), tram tracks (bit 6).
uint8_t tile_props(int tx, int ty);
enum { FEAT_NONE, FEAT_SIGNAL, FEAT_BUS, FEAT_UBAHN, FEAT_LAMP, FEAT_BENCH, FEAT_COLUMN, FEAT_ZEBRA };
#define PROP_TREES(p) ((p) & 3)
#define PROP_FEATURE(p) (((p) >> 2) & 15)
#define PROP_TRAM(p) (((p) >> 6) & 1)
const char* street_name(int tx, int ty); // "" where there isn't one
bool junction(int tx, int ty); // a road tile where streets cross
enum { LIGHT_RED, LIGHT_AMBER, LIGHT_GREEN };
int light_state(int tx, int ty, int d); // for traffic heading d (0 N, 1 E, 2 S, 3 W)
bool junction_lights(int tx, int ty); // signals here? (otherwise give way)
uint32_t hash_xy(int x, int y);
bool place_xy(const char* name, float* x, float* y); // landmark or district centre
const char* district_at(float x, float y);
bool nearest_tile(float x, float y, int radius, uint16_t want_mask, float* ox, float* oy);
#define TM(t) (1u << (t))

// --- Entities --------------------------------------------------------------------------------------

#define MAX_CARS 40
#define MAX_PEDS 64
#define MAX_BULLETS 48
#define MAX_PARTS 160
#define MAX_PICKUPS 40

enum { W_FIST, W_PISTOL, W_SMG, W_SHOTGUN, W_ROCKET, W_COUNT };

typedef struct {
    bool active;
    float x, y, a; // position, heading (radians)
    float vx, vy, spin;
    uint8_t model;
    uint8_t color;
    int16_t health; // 0..1000
    float fire; // seconds until a burning car explodes, 0 if not burning
    uint8_t driver; // DRIVER_*
    bool police;
    bool parked;
    bool mission; // a car a mission put down: traffic leaves it alone
    bool tank; // the army's tank: slow, tough, fires shells
    uint8_t radio; // station + 1, 0 not tuned yet
    // Traffic: heading for the centre of tile (gx, gy) going in grid direction dir.
    int16_t gx, gy;
    uint8_t dir;
    float stuck, think; // think: police aim timer, or how long a frightened driver keeps fleeing
    float overtake; // seconds left passing on the other side of the road
    bool bus, taxi; // a BVG double-decker; an ivory Berlin taxi
    float half_len; // for bumping into walls and each other
} Car;

enum { DRIVER_NONE, DRIVER_AI, DRIVER_PLAYER, DRIVER_COP };

enum { PED_CIVIL, PED_COP, PED_TARGET };
enum { PS_WALK, PS_FLEE, PS_CHASE, PS_IDLE };

typedef struct {
    bool active;
    float x, y, a;
    uint8_t kind, state, look;
    int16_t health;
    float timer, shoot;
    float anim;
    int16_t gx, gy; // walking along the pavement: the tile we're heading for
    uint8_t dir;
    float wait, dodge;
} Ped;

typedef struct {
    bool active;
    float x, y, vx, vy, life;
    uint8_t weapon;
    bool from_player;
} Bullet;

enum { P_SMOKE, P_FIRE, P_SPARK, P_BLOOD, P_SCORCH, P_SKID, P_FLASH, P_WATER };

typedef struct {
    bool active;
    uint8_t type;
    float x, y, vx, vy, life, max;
} Particle;

enum { PU_WEAPON, PU_HEALTH, PU_ARMOR, PU_BRIBE, PU_PACKAGE };

typedef struct {
    bool active;
    uint8_t type, value;
    float x, y, respawn;
} Pickup;

typedef struct {
    float x, y, a;
    int health, armor;
    long money;
    int car; // index into cars, -1 on foot
    uint8_t weapon;
    uint16_t ammo[W_COUNT];
    float fire_cd, anim, hurt;
    int wanted; // 0..5
    float wanted_cool; // seconds without being seen
    float busted;
} Player;

typedef struct {
    bool active;
    float x, y, vx, vy, a, shoot;
} Heli;

// --- Game state --------------------------------------------------------------------------------------

enum { S_TITLE, S_MENU, S_PLAY, S_PAUSE, S_MAP, S_BRIEF, S_PASSED, S_FAILED, S_WASTED, S_BUSTED, S_CONTROLS, S_END };
enum { MODE_FREE, MODE_STORY };

#define MISSION_STEPS 4

typedef struct {
    uint8_t type;
    const char* place;
    const char* text;
    uint16_t time;
    uint8_t wanted, need_car, value, hint, vehicle, health;
} Step;

typedef struct {
    const char* title;
    const char* start;
    uint8_t steps;
    uint16_t reward, cash;
    uint8_t weapon, ammo, armor;
    Step step[MISSION_STEPS];
} Mission;

typedef struct {
    int state, mode;
    float time;
    uint32_t keys, pressed; // held, newly pressed this frame
    Player p;
    Car cars[MAX_CARS];
    Ped peds[MAX_PEDS];
    Bullet bullets[MAX_BULLETS];
    Particle parts[MAX_PARTS];
    Pickup pickups[MAX_PICKUPS];
    Heli heli;
    float cam_x, cam_y, shake;
    // Messages.
    char msg[64];
    float msg_time;
    char big[32]; // big centre text ("WASTED")
    const char* area;
    float area_time;
    // Menus.
    int sel;
    bool quit;
    // Story.
    int mission, step, kills, page, saved;
    int target_car;
    float step_time; // seconds left, 0 for no limit
    float tx, ty; // objective position
    bool has_target;
    Mission m;
    char fail_reason[32];
    // Radio.
    int station; // -1 off
    float radio_banner;
    // Robbing shops.
    int robbed; // tills robbed in total
    float rob_hold; // seconds spent holding up the shop in front of you
    int rob_shop; // which shop, -1 none
    float shop_cool[GTF_SHOP_COUNT];
    // Story targets that blew up or went down.
    bool heli_down, tank_down;
    // Stats for the session.
    int peds_killed, cars_stolen, cops_killed;
    // The city map screen.
    float map_x, map_y;
    int map_zoom; // 0 whole city .. 4 street level
    int map_pick; // the landmark Q last jumped to
    float title_time;
    float mouse_dx; // mouse movement since the last frame (turns you on foot)
    float state_time; // seconds in the current state
    bool photo; // tests: no HUD, the title camera circles (cam_x, cam_y)
} Game;

extern Game G;

// --- Modules -----------------------------------------------------------------------------------------

void render_hud(void);
void render_screen(void); // menus and overlays for the current state

void world_reset(float x, float y);
void world_update(float dt);
int car_spawn(uint8_t model, float x, float y, float a, uint8_t driver);
void car_damage(int i, int amount);
int ped_spawn(uint8_t kind, float x, float y);
float model_half_len(int model, bool bus); // models.c
bool car_is_boat(const Car* c);
const char* weapon_name(int w);
int nearest_pickup(uint8_t type, float x, float y);
int nearest_shop(uint8_t type, float x, float y, float* sx, float* sy);
void shop_xy(int i, float* x, float* y);
void explode(float x, float y);
void particle(uint8_t type, float x, float y, float vx, float vy, float life);
void show_msg(const char* text);
void set_wanted(int stars);
void add_wanted(int stars);

bool mission_load(int index, Mission* m);
const char* briefing_page(int mission, int page, int* pages);
int mission_count(void);
void story_start(int index);
void story_update(float dt);
void story_ped_killed(Ped* p);
void story_car_destroyed(int car);
const char* story_objective(void);
void story_continue(void); // from the briefing into the mission
void save_game(void);

// GPS (nav.c).
enum { NAV_WAYPOINT, NAV_MISSION };
enum { NAV_NONE, NAV_STRAIGHT, NAV_LEFT, NAV_RIGHT, NAV_ARRIVE };
void nav_set(float x, float y, int kind);
void nav_clear(void);
bool nav_active(int* kind, float* x, float* y);
void nav_set_auto(bool on); // route to mission objectives by itself
bool nav_auto(void);
void nav_update(float dt);
int nav_path(int* from, const int16_t** xs, const int16_t** ys); // cells; nav_cell_x turns one into map units
float nav_cell_x(int c);
int nav_next(float* metres, const char** street, float* total_m);

void audio_init(void);
void audio_radio(int station); // -1 off
int audio_stations(void);
const char* audio_station_name(int s);
const char* audio_now_playing(int s);
void audio_music(int song); // play one song (menus), -1 stop
void sfx_shot(int weapon);
void sfx_explosion(void);
void sfx_hit(void);
void sfx_pickup(void);
void sfx_crash(float strength);
void sfx_siren(bool on);
void audio_engine(float speed); // engine hum while driving, 0 off
