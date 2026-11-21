#pragma once

#include "gtf.h"

// The loading screen: a slideshow of Berlin photos cut to the theme, with the GTF BERLIN logo.
// It runs for the length of the theme; holding Down for SKIP_HOLD_MS skips it.
#define SKIP_HOLD_MS 3000

void gtf_loading_begin(GTFGame* game);
void gtf_loading_tick(GTFGame* game);
void gtf_loading_input(GTFGame* game, InputEvent* input);
void gtf_loading_draw(Canvas* canvas, GTFGame* game);
void gtf_loading_end(GTFGame* game);
