#pragma once

#include "gtf.h"

typedef enum {
    StepGoto, // reach place; need_car and value (minimum car rarity) can apply
    StepStealCar, // get into any car of at least rarity `value`
    StepLoseCops,
    StepGetWeapon,
    StepGetArmor,
    StepKill, // take out `value` targets (at least one) near place
    StepDownHeli,
    StepDestroyTank,
    StepStealModel, // a specific model (`value`) is parked near place; get into it
    StepSurvive, // stay alive until the timer runs out
    StepDestroyCar, // a specific model (`value`) is parked near place; wreck it
    StepRob, // rob `value` tills
} StepType;

typedef struct {
    uint8_t type; // StepType
    const char* place;
    const char* text;
    uint16_t time_limit;
    uint8_t set_wanted;
    bool need_car;
    uint8_t value;
    uint8_t hint; // ShopType + 1: point the arrow at the nearest shop of that type
    uint8_t vehicle; // GTF_KIND + 1: the step needs this kind of vehicle
    uint8_t min_health; // delivered vehicle must be at least this healthy
} MissionStep;

#define MISSION_PAGES 3
#define MISSION_STEPS 4

typedef struct {
    const char* title;
    const char* start;
    MissionStep steps[MISSION_STEPS];
    uint8_t step_count;
    uint16_t reward;
    uint16_t cash; // money in your pocket at the start
    uint8_t weapon; // WeaponType handed over at the start
    uint8_t ammo;
    uint8_t armor;
} Mission;

const Mission* gtf_story_mission(GTFGame* game); // the current one, loaded from the SD card
const Mission* gtf_story_mission_loaded(GTFGame* game); // NULL until loaded (for drawing)
extern const uint8_t gtf_mission_count;

void gtf_story_load(GTFGame* game);
void gtf_story_open(GTFGame* game);
void gtf_story_start_mission(GTFGame* game);
void gtf_story_tick(GTFGame* game);
void gtf_story_fail(GTFGame* game, const char* reason);
void gtf_story_next(GTFGame* game);
void gtf_story_pick(GTFGame* game, int delta); // choose another unlocked mission
bool gtf_story_can_pick(GTFGame* game, int delta);
void gtf_story_target_killed(GTFGame* game);
void gtf_story_vehicle_destroyed(GTFGame* game, bool tank);
bool gtf_story_target(GTFGame* game, float* x, float* y);

// Briefings are in files/briefings.txt and read from the SD card when needed.
int gtf_story_page_count(GTFGame* game);
int gtf_story_pages_loaded(GTFGame* game); // -1 until loaded
const char* gtf_story_page(GTFGame* game, int page);
