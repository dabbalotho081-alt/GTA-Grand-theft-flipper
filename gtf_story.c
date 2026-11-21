#include "gtf_story.h"
#include "gtf_missions.h"
#include "gtf_shops.h"
#include "gtf_extras.h"

#include <storage/storage.h>

#define SAVE_PATH APP_DATA_PATH("story.sav")
#define ARRIVE_RADIUS 32
#define BOAT_ARRIVE_RADIUS 100 // landmarks sit on land, so boats only need to get close
#define TARGET_SPAWN_RADIUS 140

#define DOWNED_HELI 1
#define DOWNED_TANK 2

static const char* const WRONG_CAR = "Not in that car!";
static const char* const TOO_DAMAGED = "Too damaged! Fix it up";


#define BRIEFINGS_PATH APP_ASSETS_PATH("briefings.txt")
#define BRIEFING_MAX 256

// The briefing on screen: one mission's pages, read out of files/briefings.txt.
static char briefing[BRIEFING_MAX];
static const char* briefing_pages[MISSION_PAGES];
static uint8_t briefing_count;
static int8_t briefing_mission = -1;

// Copies the block after "@<mission + 1>" up to the next "@" line, then splits it on "~" lines.
static void load_briefing(int mission) {
    briefing_mission = (int8_t)mission;
    briefing_count = 0;
    size_t len = 0;
    bool capturing = false, line_start = true, done = false, in_header = false;
    int header = -1; // parsing the number after an "@"
    char chunk[64];
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, BRIEFINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t got;
        while(!done && (got = storage_file_read(file, chunk, sizeof(chunk))) > 0) {
            for(size_t k = 0; k < got && !done; k++) {
                char c = chunk[k];
                if(header >= 0) {
                    if(c >= '0' && c <= '9') {
                        header = header * 10 + (c - '0');
                        continue;
                    }
                    if(header == mission + 1) capturing = true;
                    header = -1;
                    in_header = true;
                }
                if(in_header) {
                    // Skip the title after the number, to the end of the line.
                    if(c == '\n') {
                        in_header = false;
                        line_start = true;
                    }
                    continue;
                }
                if(line_start && c == '@') {
                    if(capturing) done = true;
                    header = 0;
                    line_start = false;
                    continue;
                }
                if(!capturing) {
                    line_start = c == '\n';
                    continue;
                }
                if(len + 1 < BRIEFING_MAX) briefing[len++] = c;
                line_start = c == '\n';
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    while(len > 0 && briefing[len - 1] == '\n') len--;
    briefing[len] = 0;
    if(len == 0) return;

    // Split into pages at lines holding just "~".
    briefing_pages[briefing_count++] = briefing;
    for(char* p = briefing; *p; p++) {
        if(p[0] == '\n' && p[1] == '~' && (p[2] == '\n' || p[2] == 0)) {
            p[0] = 0;
            if(briefing_count < MISSION_PAGES && p[2]) briefing_pages[briefing_count++] = p + 3;
            if(!p[2]) break;
            p += 2;
        }
    }
}

// Reads the briefing from the SD card. Game thread only: drawing never touches the card.
int gtf_story_page_count(GTFGame* game) {
    gtf_story_mission(game);
    if(briefing_mission != game->story.mission) load_briefing(game->story.mission);
    return briefing_count;
}

// For drawing: what has already been loaded, without reading the card.
int gtf_story_pages_loaded(GTFGame* game) {
    return briefing_mission == game->story.mission ? briefing_count : -1;
}

const char* gtf_story_page(GTFGame* game, int page) {
    int n = gtf_story_pages_loaded(game);
    if(n < 0) return "";
    if(page >= n) return "(Briefing missing\non the SD card)";
    return briefing_pages[page];
}

// The missions themselves are on the SD card (files/missions.bin, written by tools/gen_missions.py);
// only the one being played is in RAM.
const uint8_t gtf_mission_count = GTF_MISSION_COUNT;

#define MISSIONS_PATH APP_ASSETS_PATH("missions.bin")
#define MISSIONS_HEADER 5 // "GTFQ" and the count, then an offset per mission and one past the end

static char mission_buf[MISSION_RECORD_MAX + 1];
static Mission mission_cache;
static int8_t mission_index = -1;

// If the file can't be read: a harmless stand-in so nothing points at garbage.
static const Mission MISSING = {
    .title = "Missions missing",
    .start = "Hauptbahnhof",
    .steps = {{.type = StepGoto, .place = "Alexanderplatz", .text = "Reinstall the app"}},
    .step_count = 1,
};

static const char* take_string(const char** p, const char* end) {
    const char* s = *p;
    while(*p < end && **p) (*p)++;
    if(*p < end) (*p)++; // the terminator
    return *s ? s : NULL;
}

static uint8_t take_u8(const char** p) {
    return (uint8_t) * (*p)++;
}

static uint16_t take_u16(const char** p) {
    uint16_t v = (uint8_t)(*p)[0] | ((uint8_t)(*p)[1] << 8);
    *p += 2;
    return v;
}

static bool load_mission(int i) {
    uint8_t off[4] = {0};
    size_t len = 0;
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, MISSIONS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_seek(file, MISSIONS_HEADER + 2 * i, true) && storage_file_read(file, off, 4) == 4) {
        uint16_t start = off[0] | (off[1] << 8), end = off[2] | (off[3] << 8);
        len = end > start ? end - start : 0;
        ok = len > 0 && len <= MISSION_RECORD_MAX && storage_file_seek(file, start, true) &&
             storage_file_read(file, mission_buf, len) == len;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) return false;

    const char* p = mission_buf;
    const char* end = mission_buf + len;
    Mission* m = &mission_cache;
    memset(m, 0, sizeof(*m));
    m->title = take_string(&p, end);
    m->start = take_string(&p, end);
    m->step_count = take_u8(&p);
    m->reward = take_u16(&p);
    m->cash = take_u16(&p);
    m->weapon = take_u8(&p);
    m->ammo = take_u8(&p);
    m->armor = take_u8(&p);
    if(!m->title || !m->start || m->step_count < 1 || m->step_count > MISSION_STEPS) return false;
    for(int k = 0; k < m->step_count; k++) {
        MissionStep* s = &m->steps[k];
        s->type = take_u8(&p);
        s->place = take_string(&p, end);
        s->text = take_string(&p, end);
        if(!s->text) s->text = "";
        s->time_limit = take_u16(&p);
        s->set_wanted = take_u8(&p);
        s->need_car = take_u8(&p);
        s->value = take_u8(&p);
        s->hint = take_u8(&p);
        s->vehicle = take_u8(&p);
        s->min_health = take_u8(&p);
        if(p > end) return false;
    }
    return true;
}

// The current mission, read from the SD card if needed. Game thread only.
const Mission* gtf_story_mission(GTFGame* game) {
    if(mission_index != (int8_t)game->story.mission) {
        mission_index = (int8_t)game->story.mission;
        if(!load_mission(game->story.mission)) {
            mission_cache = MISSING;
        }
    }
    return &mission_cache;
}

// For drawing: the current mission only if it's already loaded.
const Mission* gtf_story_mission_loaded(GTFGame* game) {
    return mission_index == (int8_t)game->story.mission ? &mission_cache : NULL;
}

static const Mission* current(GTFGame* game) {
    return gtf_story_mission(game);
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
    gtf_story_page_count(game); // read it now, not while drawing
}

static int pier_named(GTFGame* game, const char* name) {
    int best = -1;
    float best_d = 0;
    for(int i = 0; i < GTF_PIER_COUNT; i++) {
        if(strcmp(gtf_piers[i].name, name) != 0) continue;
        float d = gtf_dist_sq(game->player.x, game->player.y, gtf_piers[i].tx * TILE_SIZE, gtf_piers[i].ty * TILE_SIZE);
        if(best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

// Where a step's place really is: a named pier for boat steps, otherwise the landmark.
static void step_place(GTFGame* game, const MissionStep* s, float* x, float* y) {
    if(game->story.pier >= 0) {
        *x = (float)(gtf_piers[game->story.pier].tx * TILE_SIZE + TILE_SIZE / 2);
        *y = (float)(gtf_piers[game->story.pier].ty * TILE_SIZE + TILE_SIZE / 2);
        return;
    }
    gtf_place_xy(s->place, x, y);
}

static void begin_step(GTFGame* game) {
    const MissionStep* s = current_step(game);
    game->story.pier = (s->place && s->vehicle == GTF_KIND_BOAT + 1) ? (int16_t)pier_named(game, s->place) : -1;
    game->story.base = game->stats.stores_robbed;
    game->story.timer = s->time_limit * TICKS_PER_SECOND;
    game->story.target_spawned = false;
    game->story.kills = 0;
    game->story.downed = 0;
    game->story.target_car = -1;
    if(s->set_wanted) gtf_set_wanted(game, s->set_wanted);
    gtf_show_message(game, s->text);
}

void gtf_story_start_mission(GTFGame* game) {
    const Mission* m = current(game);
    float x, y;
    gtf_place_xy(m->start, &x, &y);
    gtf_reset_world(game, x, y);
    game->mode = ModeStory;
    game->player.money = m->cash;
    if(m->weapon != WeaponNone) {
        game->player.weapon = m->weapon;
        game->player.ammo[m->weapon] = m->ammo;
    }
    game->player.armor = m->armor;
    game->story.step = 0;
    game->story.reward = m->reward;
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
    // Replaying an earlier mission never moves your progress back.
    if(next > game->story.saved) {
        save(next);
        game->story.saved = next;
    }
    gtf_extras_save(game);
    game->story.mission = next;
    game->story.page = 0;
    game->state = GameStateBriefing;
    gtf_story_page_count(game); // read it now, not while drawing
}

// Left/Right on a briefing: any mission up to the furthest one reached.
void gtf_story_pick(GTFGame* game, int delta) {
    int last = game->story.saved < gtf_mission_count ? game->story.saved : gtf_mission_count - 1;
    int m = game->story.mission + delta;
    if(m < 0 || m > last) return;
    game->story.mission = (uint8_t)m;
    game->story.page = 0;
    gtf_story_page_count(game);
}

bool gtf_story_can_pick(GTFGame* game, int delta) {
    int last = game->story.saved < gtf_mission_count ? game->story.saved : gtf_mission_count - 1;
    int m = game->story.mission + delta;
    return m >= 0 && m <= last;
}

void gtf_story_target_killed(GTFGame* game) {
    if(game->mode != ModeStory || game->state != GameStatePlaying) return;
    const MissionStep* s = current_step(game);
    if(s->type != StepKill) return;
    int needed = s->value ? s->value : 1;
    if(++game->story.kills >= needed) {
        complete_step(game);
        return;
    }
    // Bring in the next target.
    static char msg[24];
    snprintf(msg, sizeof(msg), "%d down, %d to go", game->story.kills, needed - game->story.kills);
    gtf_show_message(game, msg);
    game->story.target_spawned = false;
}

void gtf_story_vehicle_destroyed(GTFGame* game, bool tank) {
    game->story.downed |= tank ? DOWNED_TANK : DOWNED_HELI;
}

static bool shop_hint(const MissionStep* s, GTFGame* game, float* x, float* y) {
    if(!s->hint) return false;
    int i = gtf_nearest_shop((ShopType)(s->hint - 1), game->player.x, game->player.y);
    if(i < 0) return false;
    *x = (float)(gtf_shops[i].tx * TILE_SIZE + TILE_SIZE / 2);
    *y = (float)(gtf_shops[i].ty * TILE_SIZE + TILE_SIZE / 2);
    return true;
}

bool gtf_story_target(GTFGame* game, float* x, float* y) {
    // A mission is in progress whenever story mode has a live game (playing, paused or on the map).
    if(game->mode != ModeStory || !game->has_game) return false;
    const MissionStep* s = current_step(game);
    switch(s->type) {
    case StepDownHeli:
        if(!game->heli.active) return false;
        *x = game->heli.x;
        *y = game->heli.y;
        return true;
    case StepDestroyTank:
        if(!game->tank.active) return false;
        *x = game->tank.x;
        *y = game->tank.y;
        return true;
    case StepStealModel:
    case StepDestroyCar:
        if(game->story.target_car >= 0 && game->cars[game->story.target_car].active) {
            *x = game->cars[game->story.target_car].x;
            *y = game->cars[game->story.target_car].y;
            return true;
        }
        break;
    case StepKill:
        if(game->story.target_spawned) {
            for(int i = 0; i < MAX_NPCS; i++) {
                if(game->npcs[i].active && game->npcs[i].role == NpcRoleTarget) {
                    *x = game->npcs[i].x;
                    *y = game->npcs[i].y;
                    return true;
                }
            }
            return false;
        }
        break;
    default:
        break;
    }
    if(s->place) {
        step_place(game, s, x, y);
        return true;
    }
    return shop_hint(s, game, x, y);
}

static bool car_good_enough(GTFGame* game, const MissionStep* s) {
    Player* p = &game->player;
    if(!p->in_car) return false;
    const Car* car = &game->cars[p->car_index];
    const GTFCarModel* m = &gtf_car_models[car->type];
    if(s->vehicle && m->kind != s->vehicle - 1) return false;
    if(s->type == StepStealModel) return car->type == s->value;
    return m->rarity >= s->value;
}

static bool healthy_enough(GTFGame* game, const MissionStep* s) {
    return !s->min_health || game->cars[game->player.car_index].health >= s->min_health;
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
        if(s->type == StepSurvive) {
            complete_step(game);
        } else {
            gtf_story_fail(game, "Too slow!");
        }
        return;
    }

    float tx = 0, ty = 0;
    if(s->place) step_place(game, s, &tx, &ty);
    float radius = (s->vehicle == GTF_KIND_BOAT + 1 && game->story.pier < 0) ? BOAT_ARRIVE_RADIUS : ARRIVE_RADIUS;
    bool near = s->place && gtf_dist_sq(p->x, p->y, tx, ty) < radius * radius;
    bool needs_vehicle = s->need_car || s->vehicle;

    switch(s->type) {
    case StepGoto:
        if(!near) break;
        if(!needs_vehicle || (car_good_enough(game, s) && healthy_enough(game, s))) {
            complete_step(game);
        } else if(p->in_car && car_good_enough(game, s)) {
            if(game->message != TOO_DAMAGED) gtf_show_message(game, TOO_DAMAGED);
        } else if(game->message != WRONG_CAR) {
            gtf_show_message(game, WRONG_CAR);
        }
        break;
    case StepStealCar:
        if(car_good_enough(game, s)) complete_step(game);
        break;
    case StepStealModel:
    case StepDestroyCar:
        if(game->story.target_car < 0 && gtf_dist_sq(p->x, p->y, tx, ty) < TARGET_SPAWN_RADIUS * TARGET_SPAWN_RADIUS) {
            game->story.target_car = (int8_t)gtf_spawn_parked_car(game, s->value, tx, ty);
        }
        if(s->type == StepStealModel && car_good_enough(game, s)) complete_step(game);
        if(s->type == StepDestroyCar && game->story.target_car >= 0) {
            const Car* car = &game->cars[game->story.target_car];
            if(!car->active || car->fire) complete_step(game);
        }
        break;
    case StepRob:
        if(game->stats.stores_robbed - game->story.base >= s->value) complete_step(game);
        break;
    case StepSurvive:
        // The heat doesn't let up until the timer runs out.
        if(p->wanted_level < s->set_wanted) gtf_set_wanted(game, s->set_wanted);
        break;
    case StepLoseCops:
        if(p->wanted_level == 0) complete_step(game);
        break;
    case StepGetWeapon:
        if(gtf_armed(p)) complete_step(game);
        break;
    case StepGetArmor:
        if(p->armor > 0) complete_step(game);
        break;
    case StepDownHeli:
        if(game->story.downed & DOWNED_HELI) complete_step(game);
        break;
    case StepDestroyTank:
        if(game->story.downed & DOWNED_TANK) complete_step(game);
        break;
    case StepKill:
        if(!game->story.target_spawned &&
           gtf_dist_sq(p->x, p->y, tx, ty) < TARGET_SPAWN_RADIUS * TARGET_SPAWN_RADIUS) {
            if(gtf_spawn_target(game, tx, ty) >= 0) {
                game->story.target_spawned = true;
                if(game->story.kills == 0) gtf_show_message(game, "Target spotted!");
            }
        }
        break;
    }
}
