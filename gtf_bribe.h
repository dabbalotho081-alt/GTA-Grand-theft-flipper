#pragma once

#include "gtf.h"

// Police bribes: star pickups on the streets of ten districts. Each takes off one wanted star
// and comes back a couple of minutes after it's used.
bool gtf_bribe_marker(GTFGame* game, int i, float* x, float* y); // false if not shown
void gtf_bribe_tick(GTFGame* game);
