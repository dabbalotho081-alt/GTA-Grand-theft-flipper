#pragma once

#include "gtf.h"

typedef enum {
    ItemWeapon,
    ItemArmor,
    ItemHeal,
    ItemCarMod, // value: a CAR_MOD_* bit
} ItemKind;

typedef struct {
    const char* name;
    uint16_t price;
    ItemKind kind;
    uint8_t value;
} ShopItem;

#define SHOP_MAX_ITEMS 5
#define RESPRAY_PRICE 500
#define RESPAWN_FEE 500

const char* gtf_shop_name(ShopType type);
int gtf_shop_items(ShopType type, const ShopItem** items);
void gtf_shops_tick(GTFGame* game);
void gtf_shop_buy(GTFGame* game);
void gtf_respawn(GTFGame* game, ShopType at);
bool gtf_classic_load(GTFGame* game);
void gtf_classic_save(GTFGame* game);
void gtf_shops_settle(GTFGame* game);
void gtf_dealer_buy(GTFGame* game);
bool gtf_shop_can_rob(GTFGame* game);
int gtf_nearest_shop(ShopType type, float x, float y);
