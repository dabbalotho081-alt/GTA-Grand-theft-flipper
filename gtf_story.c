#include "gtf_story.h"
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

#define GOTO(p, t) {.type = StepGoto, .place = p, .text = t}
#define DRIVE(p, t) {.type = StepGoto, .place = p, .text = t, .need_car = true}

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

const Mission gtf_missions[] = {
    // Chapter 1: arrival.
    {
        .title = "Welcome to Berlin",
        .start = "Hauptbahnhof",
        .steps = {GOTO("Rosenthaler Platz", "Go to Rosenthaler Platz")},
        .step_count = 1,
        .reward = 50,
    },
    {
        .title = "Wheels",
        .start = "Rosenthaler Platz",
        .steps = {{.type = StepStealCar, .text = "Steal a car"},
                  DRIVE("Kottbusser Tor", "Drive to Kottbusser Tor")},
        .step_count = 2,
        .reward = 80,
    },
    {
        .title = "Hot Delivery",
        .start = "Kottbusser Tor",
        .steps = {GOTO("Alexanderplatz", "Get the package"),
                  {.type = StepGoto, .place = "East Side Gallery", .text = "Deliver it!", .time_limit = 120}},
        .step_count = 2,
        .reward = 120,
    },
    {
        .title = "Clean Getaway",
        .start = "East Side Gallery",
        .steps = {{.type = StepLoseCops, .text = "Lose the cops", .set_wanted = 2},
                  GOTO("Tempelhofer Feld", "Hide at Tempelhofer Feld")},
        .step_count = 2,
        .reward = 150,
    },
    {
        .title = "Turf War",
        .start = "Tempelhofer Feld",
        .steps = {{.type = StepGetWeapon, .place = "Checkpoint Charlie", .text = "Get a gun"},
                  {.type = StepKill, .place = "Hermannplatz", .text = "Take out the dealer", .value = 1}},
        .step_count = 2,
        .reward = 200,
    },
    {
        .title = "Ku'damm Run",
        .start = "Hermannplatz",
        .steps = {{.type = StepStealCar, .text = "Steal a car"},
                  {.type = StepGoto, .place = "Kurfuerstendamm", .text = "Race to the Ku'damm!", .time_limit = 100, .need_car = true}},
        .step_count = 2,
        .reward = 250,
    },
    {
        .title = "Heat",
        .start = "Kurfuerstendamm",
        .steps = {{.type = StepGoto, .place = "Olympiastadion", .text = "Reach the Olympiastadion", .set_wanted = 4}},
        .step_count = 1,
        .reward = 350,
    },
    {
        .title = "Last Flight",
        .start = "Treptower Park",
        .steps = {{.type = StepGoto, .place = "BER Terminal 1", .text = "Escape to BER Terminal 1", .set_wanted = 5}},
        .step_count = 1,
        .reward = 1000,
    },

    // Chapter 2: the return.
    {
        .title = "Homecoming",
        .start = "BER Terminal 1",
        .steps = {{.type = StepStealCar, .text = "Find some wheels"},
                  DRIVE("Treptower Park", "Go to Treptower Park")},
        .step_count = 2,
        .reward = 300,
    },
    {
        .title = "Gear Up",
        .start = "Treptower Park",
        .steps = {{.type = StepGetArmor, .text = "Buy armor at Waffen Kurt", .hint = ShopGun + 1},
                  GOTO("Hermannplatz", "Go to Hermannplatz")},
        .step_count = 2,
        .reward = 300,
        .cash = 1000,
        .weapon = WeaponPistol,
        .ammo = 30,
    },
    {
        .title = "Fast Company",
        .start = "Hermannplatz",
        .steps = {{.type = StepStealCar, .text = "Steal an Uncommon car+", .value = 1},
                  {.type = StepGoto, .place = "Potsdamer Platz", .text = "Race to Potsdamer Platz", .time_limit = 150, .need_car = true, .value = 1}},
        .step_count = 2,
        .reward = 450,
    },
    {
        .title = "Sky Watch",
        .start = "Potsdamer Platz",
        .steps = {{.type = StepDownHeli, .text = "Shoot down the chopper", .set_wanted = 4},
                  {.type = StepLoseCops, .text = "Lose the cops", .hint = ShopSpray + 1}},
        .step_count = 2,
        .reward = 600,
        .weapon = WeaponRocket,
        .ammo = 8,
    },
    {
        .title = "Lieutenants",
        .start = "Hackescher Markt",
        .steps = {{.type = StepKill, .place = "Alexanderplatz", .text = "Take out 3 lieutenants", .value = 3}},
        .step_count = 1,
        .reward = 700,
        .weapon = WeaponSMG,
        .ammo = 90,
    },
    {
        .title = "Paint Job",
        .start = "Alexanderplatz",
        .steps = {{.type = StepStealCar, .text = "Grab a car"},
                  {.type = StepLoseCops, .text = "Respray at Lack & Go", .set_wanted = 3, .hint = ShopSpray + 1},
                  GOTO("Oberbaumbruecke", "Go to Oberbaumbruecke")},
        .step_count = 3,
        .reward = 600,
        .cash = 1500,
    },
    {
        .title = "Checkpoint Run",
        .start = "Oberbaumbruecke",
        .steps = {{.type = StepStealCar, .text = "Pick your ride"},
                  {.type = StepGoto, .place = "Checkpoint Charlie", .text = "Checkpoint 1/3", .time_limit = 75, .need_car = true},
                  {.type = StepGoto, .place = "Gendarmenmarkt", .text = "Checkpoint 2/3", .time_limit = 40, .need_car = true},
                  {.type = StepGoto, .place = "Brandenburger Tor", .text = "Checkpoint 3/3", .time_limit = 45, .need_car = true}},
        .step_count = 4,
        .reward = 800,
    },
    {
        .title = "Tank Trap",
        .start = "Olympiastadion",
        .steps = {{.type = StepDestroyTank, .text = "Destroy the tank", .set_wanted = 5},
                  GOTO("Teufelsberg", "Go to the Teufelsberg")},
        .step_count = 2,
        .reward = 1200,
        .weapon = WeaponRocket,
        .ammo = 10,
    },
    {
        .title = "The Books",
        .start = "Teufelsberg",
        .steps = {GOTO("Botanischer Garten", "Go to Botanischer Garten"),
                  {.type = StepKill, .place = "Botanischer Garten", .text = "Stop Frau Lindner", .value = 1}},
        .step_count = 2,
        .reward = 1500,
        .weapon = WeaponPistol,
        .ammo = 40,
    },
    {
        .title = "Kings of Berlin",
        .start = "Botanischer Garten",
        .steps = {{.type = StepStealCar, .text = "Steal a Rare car+", .value = 2},
                  {.type = StepGoto, .place = "Fernsehturm", .text = "Drive to the Fernsehturm", .set_wanted = 3, .need_car = true, .value = 2}},
        .step_count = 2,
        .reward = 3000,
    },

    // Chapter 3: Spree Motors.
    {
        .title = "New Business",
        .start = "Fernsehturm",
        .steps = {{.type = StepStealCar, .text = "Steal a Rare car+", .value = 2},
                  {.type = StepGoto, .place = "Moabit", .text = "Deliver it to Moabit", .need_car = true, .value = 2, .min_health = 60}},
        .step_count = 2,
        .reward = 800,
    },
    {
        .title = "Night Falcon",
        .start = "Moabit",
        .steps = {{.type = StepStealModel, .place = "KaDeWe", .text = "Steal the Nachtfalke", .value = GTF_MODEL_NACHTFALKE},
                  {.type = StepGoto, .place = "Hauptbahnhof", .text = "Deliver it, 80%+ shape", .time_limit = 120, .set_wanted = 2, .need_car = true, .value = 3, .min_health = 80}},
        .step_count = 2,
        .reward = 1200,
    },
    {
        .title = "Water Route",
        .start = "Strandbad Wannsee",
        .steps = {{.type = StepStealModel, .place = "Strandbad Wannsee", .text = "Take the Havel Jet", .value = GTF_MODEL_HAVEL_JET},
                  {.type = StepGoto, .place = "Pfaueninsel", .text = "Meet off the Pfaueninsel", .set_wanted = 4, .vehicle = GTF_KIND_BOAT + 1},
                  {.type = StepLoseCops, .text = "Lose the cops", .set_wanted = 2}},
        .step_count = 3,
        .reward = 1200,
    },
    {
        .title = "Shortcut",
        .start = "Brandenburger Tor",
        .steps = {{.type = StepStealModel, .place = "Brandenburger Tor", .text = "Grab the Kiezrad 125", .value = GTF_MODEL_KIEZRAD_125},
                  {.type = StepGoto, .place = "Siegessaeule", .text = "Race to the Siegessaeule", .time_limit = 35, .vehicle = GTF_KIND_BIKE + 1},
                  {.type = StepGoto, .place = "Zoologischer Garten", .text = "On to the Zoo!", .time_limit = 30, .vehicle = GTF_KIND_BIKE + 1}},
        .step_count = 3,
        .reward = 900,
    },
    {
        .title = "The Collector",
        .start = "Zoologischer Garten",
        .steps = {{.type = StepKill, .place = "Schloss Charlottenburg", .text = "Take out all three", .value = 3}},
        .step_count = 1,
        .reward = 1500,
        .weapon = WeaponSMG,
        .ammo = 90,
    },
    {
        .title = "Export Empire",
        .start = "Schloss Charlottenburg",
        .steps = {{.type = StepStealModel, .place = "Potsdamer Platz", .text = "Steal the Hyperion", .value = GTF_MODEL_HYPERION},
                  {.type = StepGoto, .place = "BER Terminal 1", .text = "Deliver it to BER", .set_wanted = 5, .need_car = true, .value = 4, .min_health = 50}},
        .step_count = 2,
        .reward = 5000,
    },

    // Chapter 4: Old Debts.
    {
        .title = "Ashes",
        .start = "Fernsehturm",
        .steps = {GOTO("Moabit", "Check the garage"),
                  {.type = StepKill, .place = "Moabit", .text = "Take out the arsonists", .value = 2}},
        .step_count = 2,
        .reward = 900,
        .weapon = WeaponPistol,
        .ammo = 40,
    },
    {
        .title = "Burn Notice",
        .start = "Moabit",
        .steps = {{.type = StepDestroyCar, .place = "Warschauer Strasse", .text = "Blow up the Ostblitz", .value = GTF_MODEL_OSTBLITZ},
                  {.type = StepLoseCops, .text = "Lose the cops", .set_wanted = 2, .hint = ShopSpray + 1}},
        .step_count = 2,
        .reward = 1000,
        .weapon = WeaponRocket,
        .ammo = 3,
    },
    {
        .title = "Cash Run",
        .start = "Warschauer Strasse",
        .steps = {{.type = StepRob, .text = "Rob two tills", .value = 2, .hint = ShopFood + 1},
                  {.type = StepLoseCops, .text = "Lose the cops", .hint = ShopSpray + 1},
                  GOTO("Kottbusser Tor", "Meet at Kottbusser Tor")},
        .step_count = 3,
        .reward = 1100,
        .weapon = WeaponPistol,
        .ammo = 30,
    },
    {
        .title = "Hold the Field",
        .start = "Kottbusser Tor",
        .steps = {GOTO("Tempelhofer Feld", "Go to Tempelhofer Feld"),
                  {.type = StepSurvive, .text = "Hold out!", .time_limit = 60, .set_wanted = 4}},
        .step_count = 2,
        .reward = 1300,
        .weapon = WeaponSMG,
        .ammo = 99,
        .armor = 100,
    },
    {
        .title = "Bridge Run",
        .start = "East Side Gallery",
        .steps = {{.type = StepStealCar, .text = "Grab a fast car"},
                  {.type = StepGoto, .place = "Oberbaumbruecke", .text = "Bridge 1/3", .time_limit = 40, .need_car = true},
                  {.type = StepGoto, .place = "Jannowitzbruecke", .text = "Bridge 2/3", .time_limit = 45, .need_car = true},
                  {.type = StepGoto, .place = "Museumsinsel", .text = "Bridge 3/3", .time_limit = 40, .need_car = true}},
        .step_count = 4,
        .reward = 1000,
    },
    {
        .title = "Undercover",
        .start = "Museumsinsel",
        .steps = {{.type = StepStealModel, .place = "Alexanderplatz", .text = "Steal the Direktor", .value = GTF_MODEL_DIREKTOR},
                  {.type = StepGoto, .place = "Ostbahnhof", .text = "Drive it to Ostbahnhof", .need_car = true, .min_health = 90}},
        .step_count = 2,
        .reward = 1100,
    },
    {
        .title = "Lake Chase",
        .start = "Schloss Koepenick",
        .steps = {{.type = StepStealModel, .place = "Schloss Koepenick", .text = "Take the Havel Jet", .value = GTF_MODEL_HAVEL_JET},
                  {.type = StepGoto, .place = "Schmoeckwitz", .text = "Race to Schmoeckwitz", .time_limit = 150, .set_wanted = 3, .vehicle = GTF_KIND_BOAT + 1},
                  {.type = StepLoseCops, .text = "Lose the cops", .set_wanted = 2}},
        .step_count = 3,
        .reward = 1300,
    },
    {
        .title = "Air Support",
        .start = "Olympiastadion",
        .steps = {{.type = StepDownHeli, .text = "Shoot down the chopper", .set_wanted = 4},
                  {.type = StepLoseCops, .text = "Lose the cops", .set_wanted = 2}},
        .step_count = 2,
        .reward = 1400,
        .weapon = WeaponRocket,
        .ammo = 6,
        .armor = 50,
    },
    {
        .title = "Gardens",
        .start = "Marzahn",
        .steps = {{.type = StepKill, .place = "Gaerten der Welt", .text = "Take out Mira's guards", .value = 3}},
        .step_count = 1,
        .reward = 1800,
        .weapon = WeaponShotgun,
        .ammo = 40,
        .armor = 50,
    },
    {
        .title = "Iron Rain",
        .start = "Flughafen Tempelhof",
        .steps = {{.type = StepDestroyTank, .text = "Destroy the tank", .set_wanted = 5},
                  GOTO("Viktoriapark", "Regroup at Viktoriapark")},
        .step_count = 2,
        .reward = 1800,
        .weapon = WeaponRocket,
        .ammo = 10,
        .armor = 100,
    },
    {
        .title = "The Vault",
        .start = "Viktoriapark",
        .steps = {{.type = StepStealModel, .place = "Potsdamer Platz", .text = "Steal the cash van", .value = GTF_MODEL_LIEFERBLITZ},
                  {.type = StepGoto, .place = "Spandauer Zitadelle", .text = "Get it to the Zitadelle", .time_limit = 240, .set_wanted = 4, .need_car = true, .min_health = 40}},
        .step_count = 2,
        .reward = 2500,
        .armor = 100,
    },
    {
        .title = "Last Word",
        .start = "Spandauer Zitadelle",
        .steps = {GOTO("Brandenburger Tor", "Go to Brandenburger Tor"),
                  {.type = StepSurvive, .text = "Hold the gate!", .time_limit = 45, .set_wanted = 5}},
        .step_count = 2,
        .reward = 6000,
        .weapon = WeaponSMG,
        .ammo = 99,
        .armor = 100,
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
