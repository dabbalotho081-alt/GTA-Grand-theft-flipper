#pragma once

#include "gtf.h"

bool gtf_map_open(void);
void gtf_map_close(void);
// Loads the map chunks around a world position; call whenever the player moves.
void gtf_map_focus(float x, float y);
TileType gtf_get_tile(int tx, int ty);

// The 1-bit city overview lives on the SD card and is only in RAM while a map is on screen.
void gtf_overview_load(void);
void gtf_overview_free(void);
const uint8_t* gtf_overview(void); // NULL when not loaded

static inline TileType gtf_tile_at(float x, float y) {
    if(x < 0 || y < 0) return TileWater;
    return gtf_get_tile((int)x / TILE_SIZE, (int)y / TILE_SIZE);
}

static inline bool gtf_tile_driveable(TileType t) {
    return t == TileRoad || t == TileStreet || t == TileFoot || t == TileRunway || t == TileApron;
}

static inline bool gtf_tile_walkable(TileType t) {
    return gtf_tile_driveable(t) || t == TilePark;
}
