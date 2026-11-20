#pragma once

#include "gtf.h"

#define PACKAGE_REWARD 1000
#define ALL_PACKAGES_REWARD 100000

void gtf_extras_open(void);
void gtf_extras_close(void);
void gtf_extras_load(GTFGame* game);
void gtf_extras_save(GTFGame* game);

// Called every game tick while playing.
void gtf_extras_tick(GTFGame* game);

void gtf_buzz(GTFGame* game, bool strong);
int gtf_packages_found(GTFGame* game);
bool gtf_package_found(GTFGame* game, int i);

// Weather slows cars down: multiply top speed and braking by these.
float gtf_weather_grip(GTFGame* game);
const char* gtf_weather_name(Weather w);
