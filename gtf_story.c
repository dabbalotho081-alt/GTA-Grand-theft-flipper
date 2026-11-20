#include "gtf_story.h"

#include <storage/storage.h>

#define SAVE_PATH APP_DATA_PATH("story.sav")
#define ARRIVE_RADIUS 32
#define TARGET_SPAWN_RADIUS 140

const Mission gtf_missions[] = {
    {
        "Welcome to Berlin",
        "Hauptbahnhof",
        {"Kai steps off the train\nat Hauptbahnhof with\nempty pockets and one\nphone number.",
         "Cousin Dario: \"Come to\nthe Spaeti at Rosenthaler\nPlatz. I might have\nwork for you.\""},
        {{StepGoto, "Rosenthaler Platz", "Go to Rosenthaler Platz", 0, 0, false}},
        1,
        50,
    },
    {
        "Wheels",
        "Rosenthaler Platz",
        {"Dario: \"Frau Lindner\nruns every Spaeti from\nhere to the Spree. She\nneeds a car. Any car.\"",
         "\"Bring it to her garage\nat Kottbusser Tor. Try\nnot to scratch it.\""},
        {{StepStealCar, NULL, "Steal a car", 0, 0, false},
         {StepGoto, "Kottbusser Tor", "Drive to Kottbusser Tor", 0, 0, true}},
        2,
        80,
    },
    {
        "Hot Delivery",
        "Kottbusser Tor",
        {"Frau Lindner: \"Dario\nsays you are quick.\nLet us find out.\"",
         "\"Grab a package at\nAlexanderplatz and take\nit to the East Side\nGallery. Two minutes.\""},
        {{StepGoto, "Alexanderplatz", "Get the package", 0, 0, false},
         {StepGoto, "East Side Gallery", "Deliver it!", 120, 0, false}},
        2,
        120,
    },
    {
        "Clean Getaway",
        "East Side Gallery",
        {"The buyer was an\nundercover cop. Sirens\nare coming from every\ndirection.",
         "Shake them off, then\nlie low at Tempelhofer\nFeld until it is quiet."},
        {{StepLoseCops, NULL, "Lose the cops", 0, 2, false},
         {StepGoto, "Tempelhofer Feld", "Hide at Tempelhofer Feld", 0, 0, false}},
        2,
        150,
    },
    {
        "Turf War",
        "Tempelhofer Feld",
        {"The Ostkreuz crew sent\na dealer to sell on\nLindner's corner at\nHermannplatz.",
         "Lindner: \"Pick up a gun\nat Checkpoint Charlie.\nThen make sure he never\ncomes back.\""},
        {{StepGetWeapon, "Checkpoint Charlie", "Get a gun", 0, 0, false},
         {StepKill, "Hermannplatz", "Take out the dealer", 0, 0, false}},
        2,
        200,
    },
    {
        "Ku'damm Run",
        "Hermannplatz",
        {"The Ostkreuz crew wants\nrevenge. Lindner has a\ndriver waiting for you\nout west.",
         "\"He leaves the Ku'damm\nin 100 seconds. With or\nwithout you.\""},
        {{StepStealCar, NULL, "Steal a car", 0, 0, false},
         {StepGoto, "Kurfuerstendamm", "Race to the Ku'damm!", 100, 0, true}},
        2,
        250,
    },
    {
        "Heat",
        "Kurfuerstendamm",
        {"The driver hands you a\nbriefcase: the Ostkreuz\ncrew's books. Every cop\nin town wants it.",
         "\"Bring it to the old\nstadium. And keep an\neye on the sky.\""},
        {{StepGoto, "Olympiastadion", "Reach the Olympiastadion", 0, 4, false}},
        1,
        350,
    },
    {
        "Last Flight",
        "Treptower Park",
        {"Days later. Lindner\nsold you out to keep\nthe books for herself.",
         "Now the army is rolling\nin. One way out: a\nplane from BER.",
         "Don't stop. Don't look\nback."},
        {{StepGoto, "BER Terminal 1", "Escape to BER Terminal 1", 0, 5, false}},
        1,
        1000,
    },
};

const uint8_t gtf_mission_count = sizeof(gtf_missions) / sizeof(gtf_missions[0]);

static const Mission* current(GTFGame* game) {
    return &gtf_missions[game->story.mission];
}

static const MissionStep* current_step(GTFGame* game) {
    return &current(game)->steps[game->story.step];
}

void gtf_story_load(GTFGame* game) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t saved = 0;
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_read(file, &saved, 1) != 1) saved = 0;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    game->story.saved = saved < gtf_mission_count ? saved : 0;
}

static void save(uint8_t mission) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &mission, 1);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void gtf_story_open(GTFGame* game) {
    game->mode = ModeStory;
    game->story.mission = game->story.saved;
    game->story.page = 0;
    game->has_game = false;
    game->state = GameStateBriefing;
}

static void begin_step(GTFGame* game) {
    const MissionStep* s = current_step(game);
    game->story.timer = s->time_limit * TICKS_PER_SECOND;
    game->story.target_spawned = false;
    if(s->set_wanted) gtf_set_wanted(game, s->set_wanted);
    gtf_show_message(game, s->text);
}

void gtf_story_start_mission(GTFGame* game) {
    float x, y;
    gtf_place_xy(current(game)->start, &x, &y);
    gtf_reset_world(game, x, y);
    game->mode = ModeStory;
    game->story.step = 0;
    game->story.reward = current(game)->reward;
    begin_step(game);
    game->state = GameStatePlaying;
}

void gtf_story_fail(GTFGame* game, const char* reason) {
    game->story.fail_reason = reason;
    game->has_game = false;
    game->state = GameStateMissionFailed;
}

static void complete_step(GTFGame* game) {
    if(game->story.step + 1 < current(game)->step_count) {
        game->story.step++;
        begin_step(game);
        return;
    }
    game->player.money += game->story.reward * 10;
    game->has_game = false;
    game->state = GameStateMissionPassed;
}

void gtf_story_next(GTFGame* game) {
    uint8_t next = game->story.mission + 1;
    if(next >= gtf_mission_count) {
        save(0);
        game->story.saved = 0;
        game->state = GameStateStoryEnd;
        return;
    }
    save(next);
    game->story.saved = next;
    game->story.mission = next;
    game->story.page = 0;
    game->state = GameStateBriefing;
}

void gtf_story_target_killed(GTFGame* game) {
    if(game->mode == ModeStory && game->state == GameStatePlaying &&
       current_step(game)->type == StepKill) {
        complete_step(game);
    }
}

bool gtf_story_target(GTFGame* game, float* x, float* y) {
    // A mission is in progress whenever story mode has a live game (playing, paused or on the map).
    if(game->mode != ModeStory || !game->has_game) return false;
    const MissionStep* s = current_step(game);
    if(!s->place) return false;
    if(s->type == StepKill && game->story.target_spawned) {
        for(int i = 0; i < MAX_NPCS; i++) {
            if(game->npcs[i].active && game->npcs[i].is_target) {
                *x = game->npcs[i].x;
                *y = game->npcs[i].y;
                return true;
            }
        }
        return false;
    }
    gtf_place_xy(s->place, x, y);
    return true;
}

void gtf_story_tick(GTFGame* game) {
    if(game->mode != ModeStory || game->state != GameStatePlaying) return;
    const MissionStep* s = current_step(game);
    Player* p = &game->player;

    // Chase missions keep their wanted level until the step is done.
    if(s->set_wanted && s->type != StepLoseCops && p->wanted_level < s->set_wanted) {
        gtf_set_wanted(game, s->set_wanted);
    }

    if(game->story.timer > 0 && --game->story.timer == 0) {
        gtf_story_fail(game, "Too slow!");
        return;
    }

    float tx = 0, ty = 0;
    if(s->place) gtf_place_xy(s->place, &tx, &ty);
    bool near = s->place && gtf_dist_sq(p->x, p->y, tx, ty) < ARRIVE_RADIUS * ARRIVE_RADIUS;

    switch(s->type) {
    case StepGoto:
        if(near && (!s->need_car || p->in_car)) complete_step(game);
        break;
    case StepStealCar:
        if(p->in_car) complete_step(game);
        break;
    case StepLoseCops:
        if(p->wanted_level == 0) complete_step(game);
        break;
    case StepGetWeapon:
        if(gtf_armed(p)) complete_step(game);
        break;
    case StepKill:
        if(!game->story.target_spawned &&
           gtf_dist_sq(p->x, p->y, tx, ty) < TARGET_SPAWN_RADIUS * TARGET_SPAWN_RADIUS) {
            if(gtf_spawn_target(game, tx, ty) >= 0) {
                game->story.target_spawned = true;
                gtf_show_message(game, "There he is!");
            }
        }
        break;
    }
}
