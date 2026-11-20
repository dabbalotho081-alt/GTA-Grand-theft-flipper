#pragma once

#include "gtf.h"

#define RESALE_PERCENT 75

const char* gtf_house_kind(int garage);
void gtf_house_name(int i, char* buf, size_t size);
bool gtf_house_owned(GTFGame* game, int i);
bool gtf_houses_any_owned(GTFGame* game);
int gtf_house_cars(GTFGame* game, int i);
uint32_t gtf_house_resale(int i);
void gtf_format_money(char* buf, size_t size, uint32_t amount);

void gtf_property_load(GTFGame* game);
void gtf_property_save(GTFGame* game);
void gtf_property_tick(GTFGame* game);
void gtf_houses_settle(GTFGame* game);

void gtf_realty_open(GTFGame* game);
void gtf_realty_action(GTFGame* game);
void gtf_house_action(GTFGame* game);
int gtf_house_menu_items(GTFGame* game);
bool gtf_deliver_car(GTFGame* game, uint8_t type, const char** note);
