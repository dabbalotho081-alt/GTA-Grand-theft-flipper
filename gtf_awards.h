#pragma once

#include "gtf.h"

// Awards: milestones worked out from the stats and saves the game already keeps.
#define AWARD_COUNT 20

const char* gtf_award_name(int i);
uint32_t gtf_award_target(int i);
uint32_t gtf_award_progress(GTFGame* game, int i); // capped at the target
int gtf_awards_earned(GTFGame* game);
void gtf_awards_tick(GTFGame* game); // pops up newly earned awards during play
