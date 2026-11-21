#include "gtf_extras.h"

#include <furi_hal.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define SAVE_PATH APP_DATA_PATH("extras.sav")
#define SAVE_MAGIC 0x45585432u
#define SAVE_MAGIC_V1 0x45585431u // before the car radio setting
#define PICKUP_RADIUS 7
#define BUZZ_GAP_TICKS 8

typedef struct {
    uint32_t magic;
    Stats stats;
    Settings settings;
    uint8_t packages[(GTF_PACKAGE_COUNT + 7) / 8];
} ExtrasSave;

typedef struct {
    bool vibration;
    bool music;
    bool weather;
} SettingsV1;

typedef struct {
    uint32_t magic;
    Stats stats;
    SettingsV1 settings;
    uint8_t packages[(GTF_PACKAGE_COUNT + 7) / 8];
} ExtrasSaveV1;

static NotificationApp* notifications;

void gtf_extras_open(void) {
    notifications = furi_record_open(RECORD_NOTIFICATION);
}

void gtf_extras_close(void) {
    furi_record_close(RECORD_NOTIFICATION);
    notifications = NULL;
}

void gtf_extras_load(GTFGame* game) {
    game->settings.vibration = true;
    game->settings.music = true;
    game->settings.weather = true;
    game->settings.radio = true;

    union {
        ExtrasSave v2;
        ExtrasSaveV1 v1;
    } s;
    size_t got = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        got = storage_file_read(file, &s, sizeof(s));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(got == sizeof(s.v2) && s.v2.magic == SAVE_MAGIC) {
        game->stats = s.v2.stats;
        game->settings = s.v2.settings;
        memcpy(game->packages, s.v2.packages, sizeof(game->packages));
    } else if(got == sizeof(s.v1) && s.v1.magic == SAVE_MAGIC_V1) {
        // An older save: keep everything and switch the radio on.
        game->stats = s.v1.stats;
        game->settings.vibration = s.v1.settings.vibration;
        game->settings.music = s.v1.settings.music;
        game->settings.weather = s.v1.settings.weather;
        memcpy(game->packages, s.v1.packages, sizeof(game->packages));
    }
}

void gtf_extras_save(GTFGame* game) {
    ExtrasSave s;
    s.magic = SAVE_MAGIC;
    s.stats = game->stats;
    s.settings = game->settings;
    memcpy(s.packages, game->packages, sizeof(s.packages));

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &s, sizeof(s));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void gtf_buzz(GTFGame* game, bool strong) {
    if(!game->settings.vibration || !notifications) return;
    if(game->tick - game->last_buzz < BUZZ_GAP_TICKS) return;
    game->last_buzz = game->tick;
    notification_message(notifications, strong ? &sequence_double_vibro : &sequence_single_vibro);
}

bool gtf_package_found(GTFGame* game, int i) {
    return game->packages[i / 8] & (1 << (i % 8));
}

int gtf_packages_found(GTFGame* game) {
    int n = 0;
    for(int i = 0; i < GTF_PACKAGE_COUNT; i++) n += gtf_package_found(game, i);
    return n;
}

static void pick_up_packages(GTFGame* game) {
    static char msg[32];
    Player* p = &game->player;
    for(int i = 0; i < GTF_PACKAGE_COUNT; i++) {
        if(gtf_package_found(game, i)) continue;
        float x = (float)(gtf_packages[i].tx * TILE_SIZE + TILE_SIZE / 2);
        float y = (float)(gtf_packages[i].ty * TILE_SIZE + TILE_SIZE / 2);
        if(gtf_dist_sq(p->x, p->y, x, y) > PICKUP_RADIUS * PICKUP_RADIUS) continue;
        game->packages[i / 8] |= (uint8_t)(1 << (i % 8));
        int found = gtf_packages_found(game);
        p->money += PACKAGE_REWARD;
        if(found == GTF_PACKAGE_COUNT) {
            p->money += ALL_PACKAGES_REWARD;
            snprintf(msg, sizeof(msg), "ALL PACKAGES! +$100,000");
        } else {
            snprintf(msg, sizeof(msg), "Package %d/%d  +$1,000", found, GTF_PACKAGE_COUNT);
        }
        gtf_show_message(game, msg);
        gtf_buzz(game, true);
        gtf_extras_save(game);
        return;
    }
}

static bool winter(void) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    return now.month == 12 || now.month <= 2;
}

const char* gtf_weather_name(Weather w) {
    static const char* const NAMES[] = {"Clear", "Rain", "Snow"};
    return NAMES[w];
}

static void update_weather(GTFGame* game) {
    if(!game->settings.weather) {
        game->weather = WeatherClear;
        return;
    }
    if(game->weather_timer > 0) {
        game->weather_timer--;
        return;
    }
    // A new spell of weather every two to five minutes.
    Weather before = game->weather;
    game->weather = gtf_rand_range(0, 99) < 55 ? WeatherClear : (winter() ? WeatherSnow : WeatherRain);
    game->weather_timer = (uint32_t)gtf_rand_range(120, 300) * TICKS_PER_SECOND;
    if(game->weather != before) {
        gtf_show_message(
            game, game->weather == WeatherRain ? "It's starting to rain" :
                  game->weather == WeatherSnow ? "It's snowing!" :
                                                 "The sky is clearing");
    }
}

float gtf_weather_grip(GTFGame* game) {
    switch(game->weather) {
    case WeatherRain:
        return 0.85f;
    case WeatherSnow:
        return 0.7f;
    default:
        return 1.0f;
    }
}

static void update_stats(GTFGame* game) {
    static float last_x, last_y;
    static bool last_valid;
    Stats* st = &game->stats;
    Player* p = &game->player;
    if(game->tick % TICKS_PER_SECOND == 0) st->play_seconds++;
    if(last_valid) {
        float d = fabsf(p->x - last_x) + fabsf(p->y - last_y);
        // Ignore teleports such as respawns and taking a car out of a garage.
        if(d < 12) {
            if(p->in_car) {
                st->driven += (uint32_t)(d * 100);
            } else {
                st->walked += (uint32_t)(d * 100);
            }
        }
    }
    last_x = p->x;
    last_y = p->y;
    last_valid = true;
    if(p->wanted_level > st->max_wanted) st->max_wanted = (uint8_t)p->wanted_level;
    if(p->money > st->most_money) st->most_money = p->money;
}

void gtf_extras_tick(GTFGame* game) {
    pick_up_packages(game);
    update_weather(game);
    update_stats(game);
}
