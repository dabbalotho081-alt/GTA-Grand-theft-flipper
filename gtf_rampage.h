#pragma once

#include "gtf.h"

// Rampages (Classic mode): walk into a skull marker, then waste a number of people against the
// clock with the weapon it hands you. Each one can be won once per session.
void gtf_rampage_tick(GTFGame* game);
void gtf_rampage_kill(GTFGame* game);
void gtf_rampage_cancel(GTFGame* game);
bool gtf_rampage_marker(GTFGame* game, int i, float* x, float* y); // false if not shown
uint32_t gtf_rampage_timer(GTFGame* game); // ticks left, 0 if none running
const char* gtf_rampage_place(int i);
