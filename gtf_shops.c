#include "gtf_shops.h"
#include "gtf_property.h"
#include "gtf_extras.h"

#include <storage/storage.h>

#define SAVE_PATH APP_DATA_PATH("classic.sav")
#define SAVE_MAGIC 0x47544632u
#define ENTER_RADIUS 7
#define LEAVE_RADIUS 14

static const char* const NAMES[SHOP_TYPE_COUNT] = {
    "Waffen Kurt", "Imbiss", "Lack & Go", "Hospital", "Polizei", "Safehouse", "Kiez Immobilien",
    "Autohaus"};

static const ShopItem GUN_ITEMS[] = {
    {"Pistol  +30", 500, ItemWeapon, WeaponPistol},
    {"SMG  +60", 1500, ItemWeapon, WeaponSMG},
    {"Shotgun  +16", 1200, ItemWeapon, WeaponShotgun},
    {"Rockets  +5", 5000, ItemWeapon, WeaponRocket},
    {"Body armor", 800, ItemArmor, 100},
};

static const ShopItem FOOD_ITEMS[] = {
    {"Doener", 60, ItemHeal, 40},
    {"Currywurst", 40, ItemHeal, 25},
    {"Falafel wrap", 50, ItemHeal, 30},
    {"Mate soda", 20, ItemHeal, 10},
};

// Lack & Go, when the car is already clean: tuning for the car you're in.
static const ShopItem SPRAY_ITEMS[] = {
    {"Engine tune +20%", 2500, ItemCarMod, CAR_MOD_ENGINE},
    {"Armor plating", 3000, ItemCarMod, CAR_MOD_ARMOR},
};

static const ShopItem HOSPITAL_ITEMS[] = {
    {"Full treatment", 200, ItemHeal, 100},
};

static const uint8_t AMMO_PACK[WEAPON_COUNT] = {0, 30, 60, 16, 5};

typedef struct {
    uint32_t magic;
    int32_t money;
    int32_t armor;
    uint8_t weapon;
    uint8_t ammo[WEAPON_COUNT];
    uint16_t spawn_tx, spawn_ty;
} ClassicSave;

const char* gtf_shop_name(ShopType type) {
    return NAMES[type];
}

int gtf_shop_items(ShopType type, const ShopItem** items) {
    switch(type) {
    case ShopGun:
        *items = GUN_ITEMS;
        return sizeof(GUN_ITEMS) / sizeof(GUN_ITEMS[0]);
    case ShopFood:
        *items = FOOD_ITEMS;
        return sizeof(FOOD_ITEMS) / sizeof(FOOD_ITEMS[0]);
    case ShopHospital:
        *items = HOSPITAL_ITEMS;
        return 1;
    case ShopSpray:
        *items = SPRAY_ITEMS;
        return sizeof(SPRAY_ITEMS) / sizeof(SPRAY_ITEMS[0]);
    default:
        *items = NULL;
        return 0;
    }
}

static void shop_xy(int i, float* x, float* y) {
    *x = (float)(gtf_shops[i].tx * TILE_SIZE + TILE_SIZE / 2);
    *y = (float)(gtf_shops[i].ty * TILE_SIZE + TILE_SIZE / 2);
}

// A respray clears your stars and fixes any damage.
static void respray(GTFGame* game) {
    Player* p = &game->player;
    Car* car = &game->cars[p->car_index];
    if(p->wanted_level == 0 && car->health >= 100 && !car->fire) {
        // Nothing to fix: the tuning shop instead.
        game->shop_open = (int16_t)game->shop_inside;
        game->shop_sel = 0;
        game->shop_note = NULL;
        game->keys_held = 0;
        game->ok_held = false;
        game->state = GameStateShop;
        return;
    }
    if(p->money < RESPRAY_PRICE) {
        gtf_show_message(game, "Respray costs $500");
        return;
    }
    p->money -= RESPRAY_PRICE;
    gtf_set_wanted(game, 0);
    car->health = 100;
    car->fire = 0;
    gtf_smoke(game, car->x, car->y);
    gtf_show_message(game, "New paint! -$500");
}

bool gtf_shop_can_rob(GTFGame* game) {
    ShopType type = (ShopType)gtf_shops[game->shop_open].type;
    return (type == ShopGun || type == ShopFood) && gtf_armed(&game->player);
}

// Holding up the till: quick cash and a lot of attention.
static void rob(GTFGame* game) {
    static char msg[32];
    int i = game->shop_open;
    Player* p = &game->player;
    if(game->robbed_until[i] > game->tick) {
        game->shop_note = "The till is empty";
        return;
    }
    bool guns = gtf_shops[i].type == ShopGun;
    int cash = guns ? gtf_rand_range(400, 1200) : gtf_rand_range(150, 450);
    p->money += cash;
    int stars = guns ? 3 : 2;
    gtf_set_wanted(game, p->wanted_level + stars > 5 ? 5 : p->wanted_level + stars);
    game->robbed_until[i] = game->tick + 5 * 60 * TICKS_PER_SECOND;
    game->stats.stores_robbed++;
    char amount[16];
    gtf_format_money(amount, sizeof(amount), (uint32_t)cash);
    snprintf(msg, sizeof(msg), "Robbed %s! Run!", amount);
    gtf_show_message(game, msg);
    gtf_panic(game, p->x, p->y);
    gtf_buzz(game, true);
    game->keys_held = 0;
    game->state = GameStatePlaying;
}

static void enter_shop(GTFGame* game, int i) {
    Player* p = &game->player;
    ShopType type = (ShopType)gtf_shops[i].type;
    switch(type) {
    case ShopSpray:
        if(p->in_car) respray(game);
        return;
    case ShopSafe:
        if(p->in_car) return;
        if(game->mode == ModeClassic) {
            gtf_classic_save(game);
            gtf_show_message(game, "Progress saved");
        } else {
            gtf_show_message(game, "Saving: Classic mode");
        }
        return;
    case ShopRealty:
        if(!p->in_car) gtf_realty_open(game);
        return;
    case ShopDealer:
        if(p->in_car) return;
        game->dealer_note = NULL;
        game->keys_held = 0;
        game->ok_held = false;
        game->state = GameStateDealer;
        return;
    case ShopPolice:
        if(p->in_car) return;
        if(p->wanted_level > 0) {
            game->state = GameStateBusted;
        } else {
            gtf_show_message(game, "Stay out of trouble");
        }
        return;
    default:
        if(p->in_car) return;
        game->shop_open = i;
        game->shop_sel = 0;
        game->shop_note = NULL;
        game->keys_held = 0;
        game->ok_held = false;
        game->state = GameStateShop;
        return;
    }
}

void gtf_shops_tick(GTFGame* game) {
    Player* p = &game->player;
    if(game->shop_inside >= 0) {
        float x, y;
        shop_xy(game->shop_inside, &x, &y);
        if(gtf_dist_sq(p->x, p->y, x, y) > LEAVE_RADIUS * LEAVE_RADIUS) game->shop_inside = -1;
        return;
    }
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        float x, y;
        shop_xy(i, &x, &y);
        if(gtf_dist_sq(p->x, p->y, x, y) < ENTER_RADIUS * ENTER_RADIUS) {
            game->shop_inside = i;
            enter_shop(game, i);
            return;
        }
    }
}

void gtf_shop_buy(GTFGame* game) {
    const ShopItem* items;
    int n = gtf_shop_items((ShopType)gtf_shops[game->shop_open].type, &items);
    if(game->shop_sel == n && gtf_shop_can_rob(game)) {
        rob(game);
        return;
    }
    if(game->shop_sel >= n) return;
    const ShopItem* it = &items[game->shop_sel];
    Player* p = &game->player;

    if(p->money < it->price) {
        game->shop_note = "Not enough money";
        return;
    }
    switch(it->kind) {
    case ItemWeapon: {
        WeaponType w = (WeaponType)it->value;
        if(p->ammo[w] >= 99) {
            game->shop_note = "Can't carry more";
            return;
        }
        int ammo = p->ammo[w] + AMMO_PACK[w];
        p->ammo[w] = (uint8_t)(ammo > 99 ? 99 : ammo);
        p->weapon = w;
        break;
    }
    case ItemArmor:
        if(p->armor >= 100) {
            game->shop_note = "Armor is full";
            return;
        }
        p->armor = 100;
        break;
    case ItemCarMod: {
        if(!p->in_car) return;
        Car* car = &game->cars[p->car_index];
        if(car->mods & it->value) {
            game->shop_note = "Already fitted";
            return;
        }
        car->mods |= (uint8_t)it->value;
        break;
    }
    case ItemHeal:
        if(p->health >= 100) {
            game->shop_note = "You're not hungry";
            return;
        }
        p->health += it->value;
        if(p->health > 100) p->health = 100;
        break;
    }
    p->money -= it->price;
    game->shop_note = "Thanks!";
}

int gtf_nearest_shop(ShopType type, float x, float y) {
    int best = -1;
    float best_d = 0;
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        if(gtf_shops[i].type != type) continue;
        float sx, sy;
        shop_xy(i, &sx, &sy);
        float d = gtf_dist_sq(x, y, sx, sy);
        if(best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

// Wasted or busted in classic mode: lose the guns, pay up, and start again nearby.
void gtf_respawn(GTFGame* game, ShopType at) {
    int money = game->player.money - RESPAWN_FEE;
    int i = gtf_nearest_shop(at, game->player.x, game->player.y);
    float x, y;
    shop_xy(i, &x, &y);
    gtf_reset_world(game, x, y);
    game->player.money = money > 0 ? money : 0;
    gtf_shops_settle(game);
    gtf_houses_settle(game);
    game->mode = ModeClassic;
    game->state = GameStatePlaying;
    gtf_show_message(game, at == ShopHospital ? "Hospital bill: $500" : "Bail paid: $500");
}

void gtf_classic_save(GTFGame* game) {
    Player* p = &game->player;
    ClassicSave s = {SAVE_MAGIC, p->money, p->armor, (uint8_t)p->weapon, {0}, 0, 0};
    memcpy(s.ammo, p->ammo, sizeof(s.ammo));
    s.spawn_tx = (uint16_t)(p->x / TILE_SIZE);
    s.spawn_ty = (uint16_t)(p->y / TILE_SIZE);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &s, sizeof(s));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    gtf_extras_save(game);
}

// Restores money and gear and starts at the safehouse; returns false without a save.
bool gtf_classic_load(GTFGame* game) {
    ClassicSave s;
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        ok = storage_file_read(file, &s, sizeof(s)) == sizeof(s) && s.magic == SAVE_MAGIC &&
             s.spawn_tx < MAP_TILES_W && s.spawn_ty < MAP_TILES_H && s.weapon < WEAPON_COUNT;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) return false;

    gtf_reset_world(
        game, (float)(s.spawn_tx * TILE_SIZE + TILE_SIZE / 2), (float)(s.spawn_ty * TILE_SIZE + TILE_SIZE / 2));
    Player* p = &game->player;
    p->money = s.money;
    p->armor = s.armor;
    p->weapon = (WeaponType)s.weapon;
    memcpy(p->ammo, s.ammo, sizeof(p->ammo));
    gtf_shops_settle(game);
    gtf_houses_settle(game);
    gtf_show_message(game, "Welcome back");
    return true;
}

// After a respawn or load, mark any shop underfoot so it doesn't open straight away.
void gtf_shops_settle(GTFGame* game) {
    game->shop_inside = -1;
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        float x, y;
        shop_xy(i, &x, &y);
        if(gtf_dist_sq(game->player.x, game->player.y, x, y) < LEAVE_RADIUS * LEAVE_RADIUS) {
            game->shop_inside = i;
            return;
        }
    }
}

// Buys the selected model and has it delivered to a free garage spot.
void gtf_dealer_buy(GTFGame* game) {
    uint8_t model = gtf_dealer_order[game->dealer_sel];
    const GTFCarModel* m = &gtf_car_models[model];
    Player* p = &game->player;
    if(p->money < (int)m->price) {
        game->dealer_note = "Not enough money";
        return;
    }
    p->money -= (int)m->price;
    if(!gtf_deliver_car(game, model, &game->dealer_note)) p->money += (int)m->price;
}
