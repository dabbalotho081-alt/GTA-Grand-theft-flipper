#pragma once

#include "gtf.h"

typedef enum {
    StepGoto,
    StepStealCar,
    StepLoseCops,
    StepGetWeapon,
    StepKill,
} StepType;

typedef struct {
    StepType type;
    const char* place;
    const char* text;
    uint16_t time_limit;
    uint8_t set_wanted;
    bool need_car;
} MissionStep;

#define MISSION_PAGES 3
#define MISSION_STEPS 3

typedef struct {
    const char* title;
    const char* start;
    const char* pages[MISSION_PAGES];
    MissionStep steps[MISSION_STEPS];
    uint8_t step_count;
    uint16_t reward;
} Mission;

extern const Mission gtf_missions[];
extern const uint8_t gtf_mission_count;

void gtf_story_load(GTFGame* game);
void gtf_story_open(GTFGame* game);
void gtf_story_start_mission(GTFGame* game);
void gtf_story_tick(GTFGame* game);
void gtf_story_fail(GTFGame* game, const char* reason);
void gtf_story_next(GTFGame* game);
void gtf_story_target_killed(GTFGame* game);
bool gtf_story_target(GTFGame* game, float* x, float* y);
