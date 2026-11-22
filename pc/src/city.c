// The city in 3D, built from the tile map in 32 x 32 tile chunks around the camera: roads with
// markings, raised pavements, parks with trees, water between quay walls, street lamps, and
// buildings with facades and roofs.
#include "render3d.h"

#define CH 32
#define CHUNKS_X (MAP_W / CH)
#define CHUNKS_Y (MAP_H / CH)
#define CACHE 96
#define BUILDS_PER_FRAME 3

#define H_FOOT 0.6f
#define H_PARK 0.45f
#define H_LOT 0.25f
#define H_RAIL 0.35f
#define H_WATER -2.2f
#define H_BED -3.5f

typedef struct {
    int16_t cx, cy;
    int mesh;
    uint32_t used;
} Chunk;

static Chunk cache[CACHE];
static uint32_t frame_no;

static uint8_t tl(int tx, int ty) {
    return map_tile(tx, ty);
}

static float tile_ground(uint8_t t) {
    switch(t) {
    case T_FOOT:
    case T_BUILDING:
        return H_FOOT;
    case T_PARK:
    case T_FOREST:
        return H_PARK;
    case T_LOT:
    case T_SAND:
        return H_LOT;
    case T_RAIL:
        return H_RAIL;
    case T_WATER:
        return H_WATER;
    default:
        return 0;
    }
}

float ground_height(float x, float y) {
    return tile_ground(map_at(x, y));
}

float roof_height(int tx, int ty) {
    float m = building_metres(tx, ty);
    if(m <= 0) return 0;
    float h = m * HEIGHT_UNITS_PER_M;
    return h < 18 ? 18 : h;
}

static bool lane(uint8_t t) {
    return t == T_ROAD || t == T_STREET;
}

// --- Palette --------------------------------------------------------------------------------------------

static const Col FACADES[] = {
    {0.86f, 0.80f, 0.66f, 1}, {0.82f, 0.66f, 0.42f, 1}, {0.74f, 0.74f, 0.72f, 1}, {0.82f, 0.60f, 0.52f, 1},
    {0.90f, 0.89f, 0.85f, 1}, {0.62f, 0.33f, 0.26f, 1}, {0.62f, 0.68f, 0.58f, 1}, {0.66f, 0.66f, 0.62f, 1},
    {0.55f, 0.60f, 0.66f, 1}, {0.78f, 0.72f, 0.60f, 1},
};
static const Col ROOFS[] = {
    {0.30f, 0.30f, 0.32f, 1}, {0.55f, 0.28f, 0.20f, 1}, {0.50f, 0.52f, 0.55f, 1},
    {0.24f, 0.24f, 0.25f, 1}, {0.36f, 0.45f, 0.30f, 1}, {0.45f, 0.42f, 0.40f, 1},
};
#define N_FACADES (int)(sizeof(FACADES) / sizeof(FACADES[0]))
#define N_ROOFS (int)(sizeof(ROOFS) / sizeof(ROOFS[0]))

static Col ground_col(uint8_t t, int tx, int ty) {
    uint32_t h = hash_xy(tx, ty);
    switch(t) {
    case T_ROAD:
        return col(0.27f, 0.28f, 0.29f);
    case T_STREET:
        return col(0.33f, 0.34f, 0.34f);
    case T_FOOT:
        return (h & 7) ? col(0.58f, 0.57f, 0.54f) : col(0.54f, 0.53f, 0.50f);
    case T_PARK:
        return col(0.42f, 0.58f, 0.28f);
    case T_RUNWAY:
        return col(0.33f, 0.33f, 0.34f);
    case T_APRON:
        return col(0.48f, 0.48f, 0.47f);
    case T_WATER:
        return col(0.2f, 0.35f, 0.4f);
    case T_LOT:
        return (h & 3) ? col(0.46f, 0.44f, 0.41f) : col(0.42f, 0.42f, 0.40f);
    case T_RAIL:
        return col(0.44f, 0.40f, 0.36f);
    case T_FOREST:
        return col(0.27f, 0.38f, 0.19f);
    case T_SAND:
        return col(0.88f, 0.80f, 0.60f);
    default:
        return col(0.5f, 0.5f, 0.5f);
    }
}

static int ground_mat(uint8_t t) {
    switch(t) {
    case T_FOOT:
        return MAT_PAVING;
    case T_PARK:
    case T_FOREST:
        return MAT_GRASS;
    case T_LOT:
        return MAT_PAVING;
    case T_RAIL:
    case T_SAND:
        return MAT_PLAIN;
    case T_WATER:
        return MAT_WATER;
    default:
        return MAT_ASPHALT;
    }
}

static Col shade_col(Col c) {
    return col(c.r * 0.7f, c.g * 0.7f, c.b * 0.7f);
}

// --- Pieces ---------------------------------------------------------------------------------------------------

#define TREE_S 2.5f // trees grew with the city

static void tree(float x, float z, float base, uint32_t h) {
    float s = (0.8f + (h % 100) / 200.0f) * TREE_S;
    mb_box(v3(x - 0.6f * s, base, z - 0.6f * s), v3(x + 0.6f * s, base + 7 * s, z + 0.6f * s), col(0.36f, 0.27f, 0.2f), MAT_PLAIN);
    static const Col LEAVES[] = {{0.26f, 0.46f, 0.20f, 1}, {0.32f, 0.52f, 0.22f, 1}, {0.22f, 0.40f, 0.22f, 1}, {0.55f, 0.50f, 0.18f, 1}};
    Col c = LEAVES[(h >> 8) % ((h >> 4) % 9 == 0 ? 4 : 3)];
    mb_sphere(v3(x, base + 10 * s, z), 5.5f * s, 3, 6, c, MAT_LEAVES);
    mb_sphere(v3(x + 2 * s, base + 13 * s, z - 1.5f * s), 3.8f * s, 3, 5, c, MAT_LEAVES);
}

// Forests are dense, so their trees are cheap: a trunk and one or two cones.
static void forest_tree(float x, float z, uint32_t h) {
    float s = (0.8f + (h % 64) / 100.0f) * TREE_S;
    mb_box(v3(x - 0.5f * s, H_PARK, z - 0.5f * s), v3(x + 0.5f * s, H_PARK + 5 * s, z + 0.5f * s), col(0.3f, 0.22f, 0.16f), MAT_PLAIN);
    if(h & 16) {
        mb_cylinder(v3(x, H_PARK + 3 * s, z), 4.5f * s, 0, 14 * s, 5, col(0.16f, 0.32f, 0.18f), MAT_LEAVES, false);
    } else {
        mb_sphere(v3(x, H_PARK + 9 * s, z), 5 * s, 2, 5, col(0.24f, 0.40f, 0.17f), MAT_LEAVES);
    }
}

// A track down the middle of the tile: two rails on sleepers.
static void rails(int tx, int ty) {
    bool ew = tl(tx - 1, ty) == T_RAIL || tl(tx + 1, ty) == T_RAIL;
    bool ns = tl(tx, ty - 1) == T_RAIL || tl(tx, ty + 1) == T_RAIL;
    float x0 = tx * TILE, z0 = ty * TILE, y = H_RAIL, c = TILE / 2.0f;
    Col steel = col(0.55f, 0.52f, 0.5f), wood = col(0.32f, 0.25f, 0.2f);
    if(ew || !ns) {
        for(int k = -1; k <= 1; k += 2) mb_box(v3(x0, y, z0 + c + k * 2.4f - 0.3f), v3(x0 + TILE, y + 0.6f, z0 + c + k * 2.4f + 0.3f), steel, MAT_PLAIN);
        for(int i = 0; i < 12; i++) mb_box(v3(x0 + 1 + i * 4, y, z0 + c - 4.5f), v3(x0 + 2.4f + i * 4, y + 0.3f, z0 + c + 4.5f), wood, MAT_PLAIN);
    }
    if(ns) {
        for(int k = -1; k <= 1; k += 2) mb_box(v3(x0 + c + k * 2.4f - 0.3f, y, z0), v3(x0 + c + k * 2.4f + 0.3f, y + 0.6f, z0 + TILE), steel, MAT_PLAIN);
        for(int i = 0; i < 12; i++) mb_box(v3(x0 + c - 4.5f, y, z0 + 1 + i * 4), v3(x0 + c + 4.5f, y + 0.3f, z0 + 2.4f + i * 4), wood, MAT_PLAIN);
    }
}

static void lamp(float x, float z, float dx, float dz) {
    mb_cylinder(v3(x, H_FOOT, z), 0.6f, 0.4f, 26, 5, col(0.18f, 0.2f, 0.2f), MAT_PLAIN, false);
    mb_box(v3(x + dx * 3 - 0.8f, 25.4f, z + dz * 3 - 0.8f), v3(x + dx * 3 + 0.8f, 26.4f, z + dz * 3 + 0.8f), col(0.18f, 0.2f, 0.2f), MAT_PLAIN);
    mb_box(v3(x + dx * 5 - 1.5f, 24.8f, z + dz * 5 - 1.5f), v3(x + dx * 5 + 1.5f, 25.6f, z + dz * 5 + 1.5f), col(1.0f, 0.82f, 0.55f), MAT_LIGHT);
}

// A vertical wall on the edge between two tiles, from y0 up to y1. The edge runs from (ax, az) to
// (bx, bz); n points away from the solid side.
static void wall(float ax, float az, float bx, float bz, float y0, float y1, V3 n, Col c, int mat) {
    mb_quad(v3(ax, y0, az), v3(bx, y0, bz), v3(bx, y1, bz), v3(ax, y1, az), n, c, mat);
}

static const int8_t NX[4] = {0, 1, 0, -1}, NZ[4] = {-1, 0, 1, 0};

// The heights either side of each edge decide whether there's a kerb, a quay wall or a facade.
static float top_at(int tx, int ty) {
    uint8_t t = tl(tx, ty);
    return t == T_BUILDING ? roof_height(tx, ty) : tile_ground(t);
}

static void edge_walls(int tx, int ty) {
    uint8_t t = tl(tx, ty);
    float h = top_at(tx, ty);
    float x0 = tx * TILE, z0 = ty * TILE, x1 = x0 + TILE, z1 = z0 + TILE;
    for(int d = 0; d < 4; d++) {
        int nx = tx + NX[d], ny = ty + NZ[d];
        uint8_t nt = tl(nx, ny);
        float nh = top_at(nx, ny);
        // Buildings draw their own walls; water draws none (the bank does).
        if(nh >= h || t == T_WATER) continue;
        float lo = nh < H_WATER ? H_BED : nh;
        Col c;
        int mat;
        if(t == T_BUILDING) {
            uint32_t hh = hash_xy(tx / 2, ty / 2);
            c = FACADES[hh % N_FACADES];
            mat = (hh % 17 == 0) ? MAT_CONCRETE : MAT_FACADE;
            lo = nt == T_WATER ? H_BED : nh;
        } else if(nt == T_WATER) {
            c = col(0.42f, 0.40f, 0.36f);
            mat = MAT_CONCRETE;
            lo = H_BED;
        } else {
            c = col(0.7f, 0.69f, 0.66f); // kerb
            mat = MAT_PLAIN;
        }
        V3 n = v3(NX[d], 0, NZ[d]);
        switch(d) {
        case 0:
            wall(x1, z0, x0, z0, lo, h, n, c, mat);
            break;
        case 1:
            wall(x1, z1, x1, z0, lo, h, n, c, mat);
            break;
        case 2:
            wall(x0, z1, x1, z1, lo, h, n, c, mat);
            break;
        case 3:
            wall(x0, z0, x0, z1, lo, h, n, c, mat);
            break;
        }
    }
}

// Dashed centre lines, and zebra crossings where a street meets a junction.
static void markings(int tx, int ty) {
    float sx = tx * TILE, sz = ty * TILE, y = 0.04f, c = TILE / 2.0f;
    Col paint = col(0.92f, 0.92f, 0.86f);
    uint8_t t = tl(tx, ty);
    bool horiz = lane(tl(tx - 1, ty)) && lane(tl(tx + 1, ty));
    bool vert = lane(tl(tx, ty - 1)) && lane(tl(tx, ty + 1));
    if(junction(tx, ty) && !(horiz && !vert) && !(vert && !horiz)) return;
    for(int d = 0; d < 4; d++) {
        if(!junction(tx + NX[d], ty + NZ[d]) || junction(tx, ty)) continue;
        // Stripes run with the traffic, across the whole width of the street.
        float ex = sx + c + NX[d] * (c - 7), ez = sz + c + NZ[d] * (c - 7);
        for(int i = 0; i < 8; i++) {
            float o = -c + 4 + i * 5.6f;
            if(NX[d]) mb_flat(ex, y, sz + c + o, 1.8f, 0, 10, paint, MAT_PLAIN);
            else mb_flat(sx + c + o, y, ez, 1.8f, PI / 2, 10, paint, MAT_PLAIN);
        }
        return;
    }
    if(t != T_ROAD) return;
    if(horiz && !vert) {
        bool up = tl(tx, ty - 1) == T_ROAD, down = tl(tx, ty + 1) == T_ROAD;
        float z = !up && !down ? sz + c : (down && !up ? sz + TILE : -1);
        if(z >= 0) for(int i = 0; i < 2; i++) mb_flat(sx + 12 + i * 24, y, z, 0.6f, 0, 10, paint, MAT_PLAIN);
    } else if(vert && !horiz) {
        bool left = tl(tx - 1, ty) == T_ROAD, right = tl(tx + 1, ty) == T_ROAD;
        float x = !left && !right ? sx + c : (right && !left ? sx + TILE : -1);
        if(x >= 0) for(int i = 0; i < 2; i++) mb_flat(x, y, sz + 12 + i * 24, 0.6f, PI / 2, 10, paint, MAT_PLAIN);
    }
}

static void build_chunk(int cx, int cy) {
    int tx0 = cx * CH, ty0 = cy * CH;
    // Ground: runs of the same tile along each row become one quad.
    for(int ty = ty0; ty < ty0 + CH; ty++) {
        int tx = tx0;
        while(tx < tx0 + CH) {
            uint8_t t = tl(tx, ty);
            int run = 1;
            if(t != T_FOOT && t != T_PARK) {
                while(tx + run < tx0 + CH && tl(tx + run, ty) == t) run++;
            }
            if(t != T_BUILDING) {
                float y = tile_ground(t);
                float x0 = tx * TILE, x1 = (tx + run) * TILE, z0 = ty * TILE, z1 = z0 + TILE;
                mb_quad(v3(x0, y, z0), v3(x0, y, z1), v3(x1, y, z1), v3(x1, y, z0), v3(0, 1, 0), ground_col(t, tx, ty), ground_mat(t));
                if(t == T_WATER) {
                    mb_quad(v3(x0, H_BED, z0), v3(x0, H_BED, z1), v3(x1, H_BED, z1), v3(x1, H_BED, z0), v3(0, 1, 0), col(0.1f, 0.12f, 0.1f), MAT_PLAIN);
                }
            }
            tx += run;
        }
    }
    for(int ty = ty0; ty < ty0 + CH; ty++) {
        for(int tx = tx0; tx < tx0 + CH; tx++) {
            uint8_t t = tl(tx, ty);
            uint32_t h = hash_xy(tx * 3 + 11, ty * 7 + 5);
            edge_walls(tx, ty);
            float x = tx * TILE + TILE / 2.0f, z = ty * TILE + TILE / 2.0f;
            if(t == T_BUILDING) {
                float rh = roof_height(tx, ty);
                uint32_t bh = hash_xy(tx / 2, ty / 2);
                Col roof = ROOFS[(bh >> 5) % N_ROOFS];
                mb_quad(v3(tx * TILE, rh, ty * TILE), v3(tx * TILE, rh, ty * TILE + TILE), v3(tx * TILE + TILE, rh, ty * TILE + TILE),
                        v3(tx * TILE + TILE, rh, ty * TILE), v3(0, 1, 0), roof, MAT_ROOF);
                // Roof clutter on tiles inside a block: stair houses, vents and water tanks.
                bool inner = top_at(tx - 1, ty) == rh && top_at(tx + 1, ty) == rh && top_at(tx, ty - 1) == rh && top_at(tx, ty + 1) == rh;
                if(inner && h % 9 == 0) {
                    mb_box(v3(x - 12, rh, z - 9), v3(x + 9, rh + 15, z + 12), col(0.62f, 0.6f, 0.56f), MAT_CONCRETE);
                } else if(inner && h % 9 == 1) {
                    mb_box(v3(x - 6, rh, z - 6), v3(x + 6, rh + 7, z + 6), col(0.55f, 0.56f, 0.58f), MAT_PLAIN);
                    mb_box(v3(x + 9, rh, z + 3), v3(x + 15, rh + 4.5f, z + 12), col(0.5f, 0.5f, 0.52f), MAT_PLAIN);
                } else if(inner && h % 23 == 2) {
                    mb_cylinder(v3(x, rh, z), 9, 9, 18, 7, col(0.45f, 0.35f, 0.25f), MAT_PLAIN, true);
                }
                // A parapet where the roof meets a lower neighbour.
                for(int d = 0; d < 4; d++) {
                    if(top_at(tx + NX[d], ty + NZ[d]) >= rh) continue;
                    float ex = x + NX[d] * (TILE / 2.0f - 1.2f), ez = z + NZ[d] * (TILE / 2.0f - 1.2f);
                    float hx = NX[d] ? 1.2f : TILE / 2.0f, hz = NZ[d] ? 1.2f : TILE / 2.0f;
                    mb_box(v3(ex - hx, rh, ez - hz), v3(ex + hx, rh + 3.5f, ez + hz), shade_col(roof), MAT_PLAIN);
                }
            } else if(t == T_ROAD || t == T_STREET) {
                markings(tx, ty);
                // Where a street runs right up to a building, a strip of pavement along the wall.
                for(int d = 0; d < 4; d++) {
                    if(tl(tx + NX[d], ty + NZ[d]) != T_BUILDING) continue;
                    float ex = x + NX[d] * (TILE / 2.0f - 5), ez = z + NZ[d] * (TILE / 2.0f - 5);
                    float hx = NX[d] ? 5 : TILE / 2.0f, hz = NZ[d] ? 5 : TILE / 2.0f;
                    mb_box(v3(ex - hx, 0, ez - hz), v3(ex + hx, H_FOOT, ez + hz), col(0.58f, 0.57f, 0.54f), MAT_PAVING);
                }
            } else if(t == T_RAIL) {
                rails(tx, ty);
            } else if(t == T_FOREST) {
                forest_tree(tx * TILE + 10 + (h >> 4) % 28, ty * TILE + 10 + (h >> 9) % 28, h);
            } else if(t == T_PARK && h % 3 == 0) {
                tree(tx * TILE + 12 + (h >> 4) % 24, ty * TILE + 12 + (h >> 9) % 24, H_PARK, h);
            } else if(t == T_FOOT) {
                // Street trees and lamps along the kerb.
                for(int d = 0; d < 4; d++) {
                    if(!lane(tl(tx + NX[d], ty + NZ[d]))) continue;
                    float kx = x + NX[d] * (TILE / 2.0f - 5), kz = z + NZ[d] * (TILE / 2.0f - 5);
                    if((tx * 7 + ty * 13) % 3 == 0 && h % 3 != 0) tree(kx, kz, H_FOOT, h);
                    else if((tx * 3 + ty * 5) % 4 == 0) lamp(kx, kz, NX[d], NZ[d]);
                    break;
                }
            }
        }
    }
}

// --- The cache of built chunks ------------------------------------------------------------------------------

void city_reset(void) {
    for(int i = 0; i < CACHE; i++) {
        if(cache[i].used && cache[i].mesh >= 0) gpu_mesh_free(cache[i].mesh);
        cache[i].used = 0;
        cache[i].mesh = -1;
        cache[i].cx = cache[i].cy = -1;
    }
}

static Chunk* find(int cx, int cy) {
    for(int i = 0; i < CACHE; i++) {
        if(cache[i].used && cache[i].cx == cx && cache[i].cy == cy) return &cache[i];
    }
    return NULL;
}

static Chunk* build(int cx, int cy) {
    Chunk* slot = NULL;
    uint32_t oldest = 0xFFFFFFFFu;
    for(int i = 0; i < CACHE; i++) {
        if(!cache[i].used) {
            slot = &cache[i];
            break;
        }
        if(cache[i].used < oldest) {
            oldest = cache[i].used;
            slot = &cache[i];
        }
    }
    mb_begin();
    build_chunk(cx, cy);
    int reuse = slot->used ? slot->mesh : -1;
    slot->mesh = mb_upload(reuse);
    slot->cx = (int16_t)cx;
    slot->cy = (int16_t)cy;
    slot->used = frame_no;
    return slot;
}

void city_draw(V3 eye, V3 fwd, float dist) {
    frame_no++;
    static const float IDENT[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static const float WHITE[4] = {1, 1, 1, 1};
    float span = CH * TILE;
    int r = (int)(dist / span) + 1;
    int ccx = (int)(eye.x / span), ccy = (int)(eye.z / span);
    int builds = 0;
    // Nearest first, so the ground under the camera is always there.
    for(int ring = 0; ring <= r; ring++) {
        for(int dy = -ring; dy <= ring; dy++) {
            for(int dx = -ring; dx <= ring; dx++) {
                if(dx != -ring && dx != ring && dy != -ring && dy != ring) continue;
                int cx = ccx + dx, cy = ccy + dy;
                if(cx < 0 || cy < 0 || cx >= CHUNKS_X || cy >= CHUNKS_Y) continue;
                float mx = (cx + 0.5f) * span - eye.x, mz = (cy + 0.5f) * span - eye.z;
                float d = m_sqrt(mx * mx + mz * mz);
                if(d > dist + span * 0.71f) continue;
                // Behind the camera and not close: skip.
                if(d > span && (mx * fwd.x + mz * fwd.z) / d < -0.55f) continue;
                Chunk* c = find(cx, cy);
                if(!c) {
                    if(builds >= BUILDS_PER_FRAME && ring > 1) continue;
                    c = build(cx, cy);
                    builds++;
                }
                c->used = frame_no;
                if(c->mesh >= 0) gpu_draw(c->mesh, IDENT, WHITE, DRAW_OPAQUE);
            }
        }
    }
}
