#pragma once

#include "gtf.h"

static inline TileType gtf_get_tile(int tx, int ty) {
    if(tx < 0 || tx >= MAP_TILES_W || ty < 0 || ty >= MAP_TILES_H) {
        return TileWater;
    }
    int i = ty * MAP_TILES_W + tx;
    uint8_t b = gtf_map_tiles[i >> 1];
    return (TileType)((i & 1) ? (b >> 4) : (b & 0x0F));
}

static inline TileType gtf_tile_at(float x, float y) {
    if(x < 0 || y < 0) return TileWater;
    return gtf_get_tile((int)x / TILE_SIZE, (int)y / TILE_SIZE);
}

static inline bool gtf_tile_walkable(TileType t) {
    return t == TileRoad || t == TileStreet || t == TileFoot || t == TilePark;
}

static inline bool gtf_tile_driveable(TileType t) {
    return t == TileRoad || t == TileStreet || t == TileFoot;
}
