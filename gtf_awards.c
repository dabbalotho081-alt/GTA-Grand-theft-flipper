#include "gtf_awards.h"
#include "gtf_extras.h"
#include "gtf_property.h"
#include "gtf_story.h"

#define CHECK_TICKS TICKS_PER_SECOND

typedef struct {
    const char* name;
    uint32_t target;
} Award;

static const Award AWARDS[AWARD_COUNT] = {
    {"First Wheels", 1}, // cars stolen
    {"Car Thief", 50},
    {"Grand Theft Flipper", 250},
    {"Demolition Crew", 25}, // cars blown up
    {"Most Wanted", 5}, // highest wanted level
    {"Chopper Down", 1},
    {"Tank Buster", 1},
    {"Cop Trouble", 25}, // cops wasted
    {"Night Cabbie", 10}, // taxi fares
    {"Courier", 10}, // deliveries
    {"Vigilante", 10}, // criminals caught
    {"Stick-Up Artist", 5}, // stores robbed
    {"Road Trip", 100}, // km driven
    {"Marathon", 10}, // km walked
    {"Out of Berlin", 8}, // story missions (end of chapter 1)
    {"Spree Motors", 24}, // end of chapter 3
    {"Treasure Hunter", 25}, // packages
    {"Every Last One", GTF_PACKAGE_COUNT},
    {"Homeowner", 1}, // houses owned
    {"Millionaire", 1000000}, // most money held
};

const char* gtf_award_name(int i) {
    return AWARDS[i].name;
}

uint32_t gtf_award_target(int i) {
    return AWARDS[i].target;
}

static uint32_t raw_progress(GTFGame* game, int i) {
    const Stats* st = &game->stats;
    // Distances are stored in hundredths of a pixel; a pixel is about 3.5 m.
    uint32_t km_driven = st->driven / 100 * 35 / 10000, km_walked = st->walked / 100 * 35 / 10000;
    int houses = 0;
    switch(i) {
    case 0:
    case 1:
    case 2:
        return st->cars_stolen;
    case 3:
        return st->cars_blown_up;
    case 4:
        return st->max_wanted;
    case 5:
        return st->helis_downed;
    case 6:
        return st->tanks_destroyed;
    case 7:
        return st->cops_wasted;
    case 8:
        return st->taxi_fares;
    case 9:
        return st->deliveries;
    case 10:
        return st->criminals_caught;
    case 11:
        return st->stores_robbed;
    case 12:
        return km_driven;
    case 13:
        return km_walked;
    case 14:
    case 15:
        return game->story.saved;
    case 16:
    case 17:
        return (uint32_t)gtf_packages_found(game);
    case 18:
        for(int h = 0; h < GTF_HOUSE_COUNT; h++) houses += gtf_house_owned(game, h);
        return (uint32_t)houses;
    default:
        return st->most_money > 0 ? (uint32_t)st->most_money : 0;
    }
}

uint32_t gtf_award_progress(GTFGame* game, int i) {
    uint32_t v = raw_progress(game, i);
    return v > AWARDS[i].target ? AWARDS[i].target : v;
}

static uint32_t earned_mask(GTFGame* game) {
    uint32_t mask = 0;
    for(int i = 0; i < AWARD_COUNT; i++) {
        if(raw_progress(game, i) >= AWARDS[i].target) mask |= 1u << i;
    }
    return mask;
}

int gtf_awards_earned(GTFGame* game) {
    uint32_t m = earned_mask(game);
    int n = 0;
    for(; m; m &= m - 1) n++;
    return n;
}

void gtf_awards_tick(GTFGame* game) {
    static char msg[40];
    if(game->tick % CHECK_TICKS) return;
    uint32_t mask = earned_mask(game);
    if(!game->awards_known) {
        // Whatever was earned before this session doesn't pop up again.
        game->awards_seen = mask;
        game->awards_known = true;
        return;
    }
    uint32_t fresh = mask & ~game->awards_seen;
    // Wait for whatever message is up (a reward, a mission step) to finish first.
    if(!fresh || game->message_timer > 0) return;
    int i = 0;
    while(!(fresh & (1u << i))) i++;
    game->awards_seen |= 1u << i;
    snprintf(msg, sizeof(msg), "AWARD: %s", AWARDS[i].name);
    gtf_show_message(game, msg);
    gtf_buzz(game, true);
}
