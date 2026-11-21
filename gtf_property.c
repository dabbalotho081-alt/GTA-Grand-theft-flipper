#include "gtf_property.h"
#include "gtf_shops.h"
#include "gtf_map.h"

#include <storage/storage.h>

#define SAVE_PATH APP_DATA_PATH("property.sav")
#define SAVE_MAGIC 0x50524f32u
#define SAVE_MAGIC_V1 0x50524f50u
#define ENTER_RADIUS 7
#define LEAVE_RADIUS 14

static const char* const KINDS[MAX_GARAGE + 1] = {
    "", "Studio", "Flat", "Townhouse", "House", "Villa", "Mansion"};

typedef struct {
    uint32_t magic;
    uint8_t owned[(GTF_HOUSE_COUNT + 7) / 8];
    uint8_t garage[GTF_HOUSE_COUNT][MAX_GARAGE];
} PropertySave;

const char* gtf_house_kind(int garage) {
    return KINDS[garage];
}

void gtf_house_name(int i, char* buf, size_t size) {
    snprintf(buf, size, "%s %s", gtf_districts[gtf_houses[i].district].name, KINDS[gtf_houses[i].garage]);
}

bool gtf_house_owned(GTFGame* game, int i) {
    return game->house_owned[i / 8] & (1 << (i % 8));
}

int gtf_house_cars(GTFGame* game, int i) {
    int n = 0;
    for(int k = 0; k < gtf_houses[i].garage; k++) n += game->garage[i][k] != 0;
    return n;
}

uint32_t gtf_house_resale(int i) {
    return gtf_houses[i].price / 100 * RESALE_PERCENT;
}

void gtf_format_money(char* buf, size_t size, uint32_t amount) {
    if(amount >= 1000000) {
        snprintf(buf, size, "$%lu,%03lu,%03lu", (unsigned long)(amount / 1000000),
                 (unsigned long)(amount / 1000 % 1000), (unsigned long)(amount % 1000));
    } else if(amount >= 1000) {
        snprintf(buf, size, "$%lu,%03lu", (unsigned long)(amount / 1000), (unsigned long)(amount % 1000));
    } else {
        snprintf(buf, size, "$%lu", (unsigned long)amount);
    }
}

static void house_xy(int i, float* x, float* y) {
    *x = (float)(gtf_houses[i].tx * TILE_SIZE + TILE_SIZE / 2);
    *y = (float)(gtf_houses[i].ty * TILE_SIZE + TILE_SIZE / 2);
}

void gtf_property_save(GTFGame* game) {
    PropertySave s;
    s.magic = SAVE_MAGIC;
    memcpy(s.owned, game->house_owned, sizeof(s.owned));
    memcpy(s.garage, game->garage, sizeof(s.garage));

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &s, sizeof(s));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    // Money and property must stay in step, or quitting would undo a purchase.
    if(game->mode == ModeClassic) gtf_classic_save(game);
}

void gtf_property_load(GTFGame* game) {
    PropertySave s;
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        ok = storage_file_read(file, &s, sizeof(s)) == sizeof(s) &&
             (s.magic == SAVE_MAGIC || s.magic == SAVE_MAGIC_V1);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) return;
    if(s.magic == SAVE_MAGIC_V1) {
        // The first version had four models: sedan, coupe, van, sports.
        static const uint8_t UPGRADE[4] = {5, 8, 6, 15};
        for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
            for(int k = 0; k < MAX_GARAGE; k++) {
                uint8_t c = s.garage[i][k];
                s.garage[i][k] = (c >= 1 && c <= 4) ? UPGRADE[c - 1] + 1 : 0;
            }
        }
    }
    memcpy(game->house_owned, s.owned, sizeof(s.owned));
    memcpy(game->garage, s.garage, sizeof(s.garage));
}

static int free_slot(GTFGame* game, int i) {
    for(int k = 0; k < gtf_houses[i].garage; k++) {
        if(game->garage[i][k] == 0) return k;
    }
    return -1;
}

static char note_buf[40];

// Parks a newly bought car in the nearest owned house with room.
bool gtf_deliver_car(GTFGame* game, uint8_t type, const char** note) {
    int best = -1;
    float best_d = 0;
    for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
        if(!gtf_house_owned(game, i) || free_slot(game, i) < 0) continue;
        float x, y;
        house_xy(i, &x, &y);
        float d = gtf_dist_sq(game->player.x, game->player.y, x, y);
        if(best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    if(best < 0) {
        *note = gtf_houses_any_owned(game) ? "All garages are full" : "Buy a house first";
        return false;
    }
    game->garage[best][free_slot(game, best)] = type + 1;
    gtf_property_save(game);
    snprintf(note_buf, sizeof(note_buf), "Sent to %s", gtf_districts[gtf_houses[best].district].name);
    *note = note_buf;
    return true;
}

bool gtf_houses_any_owned(GTFGame* game) {
    for(size_t i = 0; i < sizeof(game->house_owned); i++) {
        if(game->house_owned[i]) return true;
    }
    return false;
}

static void enter_house(GTFGame* game, int i) {
    static char msg[40];
    Player* p = &game->player;
    if(!gtf_house_owned(game, i)) {
        char price[16];
        gtf_format_money(price, sizeof(price), gtf_houses[i].price);
        snprintf(msg, sizeof(msg), "For sale: %s", price);
        gtf_show_message(game, msg);
        return;
    }
    if(p->in_car && gtf_car_models[game->cars[p->car_index].type].kind == GTF_KIND_BOAT) {
        gtf_show_message(game, "No boats in the garage");
        return;
    }
    if(p->in_car) {
        int slot = free_slot(game, i);
        if(slot < 0) {
            gtf_show_message(game, "Garage is full");
            return;
        }
        Car* car = &game->cars[p->car_index];
        game->garage[i][slot] = car->type + 1;
        car->active = false;
        car->occupied = false;
        p->in_car = false;
        p->car_index = -1;
        p->car_speed = 0;
        house_xy(i, &p->x, &p->y);
        snprintf(msg, sizeof(msg), "Parked: %d/%d cars", gtf_house_cars(game, i), gtf_houses[i].garage);
        gtf_show_message(game, msg);
        gtf_property_save(game);
        return;
    }
    game->house_open = i;
    game->house_sel = 0;
    game->house_note = NULL;
    game->keys_held = 0;
    game->ok_held = false;
    game->state = GameStateHouse;
}

void gtf_property_tick(GTFGame* game) {
    Player* p = &game->player;
    if(game->house_inside >= 0) {
        float x, y;
        house_xy(game->house_inside, &x, &y);
        if(gtf_dist_sq(p->x, p->y, x, y) > LEAVE_RADIUS * LEAVE_RADIUS) game->house_inside = -1;
        return;
    }
    for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
        float x, y;
        house_xy(i, &x, &y);
        if(gtf_dist_sq(p->x, p->y, x, y) < ENTER_RADIUS * ENTER_RADIUS) {
            game->house_inside = i;
            enter_house(game, i);
            return;
        }
    }
}

// After a respawn or load, mark any house underfoot so it doesn't open straight away.
void gtf_houses_settle(GTFGame* game) {
    game->house_inside = -1;
    for(int i = 0; i < GTF_HOUSE_COUNT; i++) {
        float x, y;
        house_xy(i, &x, &y);
        if(gtf_dist_sq(game->player.x, game->player.y, x, y) < LEAVE_RADIUS * LEAVE_RADIUS) {
            game->house_inside = i;
            return;
        }
    }
}

void gtf_realty_open(GTFGame* game) {
    game->realty_confirm = false;
    game->realty_note = NULL;
    game->keys_held = 0;
    game->ok_held = false;
    gtf_overview_load();
    game->state = GameStateRealty;
}

void gtf_realty_action(GTFGame* game) {
    int i = game->realty_sel;
    Player* p = &game->player;
    if(gtf_house_owned(game, i)) {
        if(!game->realty_confirm) {
            game->realty_confirm = true;
            game->realty_note = "OK again to sell";
            return;
        }
        game->house_owned[i / 8] &= (uint8_t)~(1 << (i % 8));
        memset(game->garage[i], 0, sizeof(game->garage[i]));
        p->money += (int)gtf_house_resale(i);
        game->realty_confirm = false;
        game->realty_note = "Sold!";
        gtf_property_save(game);
        return;
    }
    if((uint32_t)p->money < gtf_houses[i].price) {
        game->realty_note = "Not enough money";
        return;
    }
    p->money -= (int)gtf_houses[i].price;
    game->house_owned[i / 8] |= (uint8_t)(1 << (i % 8));
    memset(game->garage[i], 0, sizeof(game->garage[i]));
    game->realty_note = "It's yours!";
    gtf_property_save(game);
}

// Garage slots, plus a save option in classic mode.
int gtf_house_menu_items(GTFGame* game) {
    return gtf_houses[game->house_open].garage + (game->mode == ModeClassic ? 1 : 0);
}

void gtf_house_action(GTFGame* game) {
    int i = game->house_open;
    int slot = game->house_sel;
    if(slot >= gtf_houses[i].garage) {
        gtf_classic_save(game);
        game->house_note = "Game saved";
        return;
    }
    uint8_t car = game->garage[i][slot];
    if(!car) {
        game->house_note = "Empty spot";
        return;
    }
    float x, y;
    house_xy(i, &x, &y);
    if(!gtf_spawn_player_car(game, car - 1, x, y)) {
        game->house_note = "No room on the street";
        return;
    }
    game->garage[i][slot] = 0;
    gtf_property_save(game);
    game->state = GameStatePlaying;
}
