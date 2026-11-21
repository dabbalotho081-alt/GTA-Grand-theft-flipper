#pragma once

#include "gtf.h"

// U-Bahn fast travel (Classic mode): walk into a station's "U" sign and ride to another one.
#define UBAHN_COUNT UBAHN_STATIONS
#define UBAHN_FARE 20

const char* gtf_ubahn_name(int i);
bool gtf_ubahn_marker(GTFGame* game, int i, float* x, float* y); // false if not shown
void gtf_ubahn_tick(GTFGame* game);
void gtf_ubahn_settle(GTFGame* game); // after spawning: don't open a station underfoot
void gtf_ubahn_ride(GTFGame* game); // to the selected destination
int gtf_ubahn_destination(GTFGame* game, int row); // the station shown on a row of the list
