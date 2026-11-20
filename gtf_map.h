#pragma once

#include "gtf.h"

static inline TileType gtf_get_tile(int tx, int ty) {
    if(tx < 0 || tx >= MAP_TILES_W || ty < 0 || ty >= MAP_TILES_H) {
        return TileWater;
    }

    // City layout: grid of roads with buildings, parks, and water edges
    bool is_major_road_h = (ty % 8 == 0) || (ty % 8 == 1);
    bool is_major_road_v = (tx % 8 == 0) || (tx % 8 == 1);
    bool is_minor_road_h = (ty % 4 == 0);
    bool is_minor_road_v = (tx % 4 == 0);

    // Water border
    if(tx <= 0 || tx >= MAP_TILES_W - 1 || ty <= 0 || ty >= MAP_TILES_H - 1) {
        return TileWater;
    }

    // Major roads (2-tile wide)
    if(is_major_road_h && is_major_road_v) {
        return TileRoad; // intersection
    }
    if(is_major_road_h) {
        return TileRoadH;
    }
    if(is_major_road_v) {
        return TileRoad;
    }

    // Minor roads (1-tile wide)
    if(is_minor_road_h || is_minor_road_v) {
        return TileSidewalk;
    }

    // Parks in specific blocks
    int block_x = tx / 8;
    int block_y = ty / 8;
    if((block_x == 2 && block_y == 2) || (block_x == 5 && block_y == 4)) {
        return TilePark;
    }

    return TileBuilding;
}

static inline bool gtf_tile_walkable(TileType t) {
    return t == TileRoad || t == TileRoadH || t == TileSidewalk || t == TilePark;
}

static inline bool gtf_tile_driveable(TileType t) {
    return t == TileRoad || t == TileRoadH || t == TileSidewalk;
}
