// The city in 3D, built from the tile map in 32 x 32 tile chunks around the camera: roads with
// markings, raised pavements, parks with trees, water between quay walls, street lamps, and
// buildings with facades and roofs.
#include "render3d.h"
#include "palette.h"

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

// --- Buildings: real colours, materials and roof shapes (from OpenStreetMap via style.z/roof.z) ----------

static Col facade_of(int tx, int ty, int* mat) {
    uint8_t st = tile_style(tx, ty);
    const float* c = FACADE_COLOURS[st & 31];
    static const int MATS[8] = {MAT_FACADE, MAT_BRICK, MAT_CURTAIN, MAT_PANEL, MAT_INDUSTRIAL, MAT_STONE, MAT_FACADE, MAT_FACADE};
    *mat = MATS[st >> 5];
    // Low plastered buildings are houses: no shop fronts, smaller windows.
    if(*mat == MAT_FACADE && building_metres(tx, ty) < 13) *mat = MAT_HOUSE;
    return col(c[0], c[1], c[2]);
}

// The roof's real colour as seen from the air where the photos have it; otherwise OSM's.
static Col roof_colour(int tx, int ty) {
    float rgb[3];
    if(roof_photo(tx, ty, rgb)) {
        // The photos are taken in bright sun through summer haze: take the light back out (a
        // curve that turns a sunlit tile roof's photo colour into its paint) and the haze's grey.
        for(int i = 0; i < 3; i++) rgb[i] *= m_sqrt(rgb[i]);
        float l = (rgb[0] + rgb[1] + rgb[2]) / 3;
        for(int i = 0; i < 3; i++) rgb[i] = m_clamp(l + (rgb[i] - l) * 1.35f, 0.03f, 0.9f);
        return col(rgb[0], rgb[1], rgb[2]);
    }
    const float* c = ROOF_COLOURS[tile_roof(tx, ty) & 15];
    return col(c[0], c[1], c[2]);
}

static int roof_shape(int tx, int ty) {
    return (tile_roof(tx, ty) >> 4) & 7;
}

// Part of the same roof: a building tile with the same roof and the same height.
static bool same_roof(int ax, int ay, int bx, int by) {
    return tl(bx, by) == T_BUILDING && tile_roof(ax, ay) == tile_roof(bx, by) && building_metres(ax, ay) == building_metres(bx, by);
}

typedef struct {
    int x0, x1, z0, z1; // the roof's extent through this tile, in tiles (inclusive)
    bool along_x; // the ridge runs east-west
    float rise, eave, top;
} Roof;

static Roof roof_of(int tx, int ty) {
    Roof r = {tx, tx, ty, ty, true, 0, 0, roof_height(tx, ty)};
    for(int k = 0; k < 12 && same_roof(tx, ty, r.x0 - 1, ty); k++) r.x0--;
    for(int k = 0; k < 12 && same_roof(tx, ty, r.x1 + 1, ty); k++) r.x1++;
    for(int k = 0; k < 12 && same_roof(tx, ty, tx, r.z0 - 1); k++) r.z0--;
    for(int k = 0; k < 12 && same_roof(tx, ty, tx, r.z1 + 1); k++) r.z1++;
    int wx = r.x1 - r.x0 + 1, wz = r.z1 - r.z0 + 1;
    r.along_x = wx > wz || (wx == wz && (hash_xy(tx, ty) & 1));
    if(roof_shape(tx, ty) == ROOF_FLAT) {
        r.eave = r.top;
        return r;
    }
    int across = r.along_x ? wz : wx;
    float rise = across * TILE * 0.5f * 0.7f; // about 35 degrees
    if(rise > 45) rise = 45;
    if(rise > r.top * 0.45f) rise = r.top * 0.45f;
    if(rise < 8) rise = 8;
    r.rise = rise;
    r.eave = r.top - rise;
    return r;
}

// How high the walls of a tile go: to the eaves of a sloping roof, the top of a flat one.
static float top_at(int tx, int ty) {
    uint8_t t = tl(tx, ty);
    if(t != T_BUILDING) return tile_ground(t);
    float rs[9];
    if(roof_samples(tx, ty, rs)) {
        float lo = rs[0];
        for(int i = 1; i < 9; i++) lo = rs[i] < lo ? rs[i] : lo;
        return lo * HEIGHT_UNITS_PER_M;
    }
    if(roof_shape(tx, ty) == ROOF_FLAT) return roof_height(tx, ty);
    return roof_of(tx, ty).eave;
}

// The roof's height above the eaves (0..1) at a point, in tiles across and along the ridge.
static float roof_f(int shape, float p, float wa, float q, float wl) {
    float fa = 1 - m_abs(p - wa / 2) / (wa / 2);
    if(shape == ROOF_GABLED) return fa;
    float ends = q < wl - q ? q : wl - q;
    float fl = shape == ROOF_HIPPED ? ends / (wa / 2) : 1 - m_abs(q - wl / 2) / (wl / 2);
    if(fl > 1) fl = 1;
    float f = fa < fl ? fa : fl;
    if(f < 0) f = 0;
    return shape == ROOF_DOME ? m_sqrt(f) : f;
}

static void roof_tri(V3 a, V3 b, V3 c, Col cl) {
    V3 n = v_norm(v_cross(v_sub(c, a), v_sub(b, a)));
    if(n.y < 0) n = v_scale(n, -1);
    mb_vert(a, n, cl, MAT_ROOF);
    mb_vert(b, n, cl, MAT_ROOF);
    mb_vert(c, n, cl, MAT_ROOF);
}

// A sloping roof over one tile: a 3x3 grid of heights catches every ridge and hip line, since
// those fall on whole or half tiles. Gable ends get a wall up to the roof line.
static void pitched_roof(int tx, int ty) {
    Roof r = roof_of(tx, ty);
    int shape = roof_shape(tx, ty);
    Col rc = roof_colour(tx, ty);
    int mat;
    Col fc = facade_of(tx, ty, &mat);
    float wa = (float)(r.along_x ? r.z1 - r.z0 + 1 : r.x1 - r.x0 + 1);
    float wl = (float)(r.along_x ? r.x1 - r.x0 + 1 : r.z1 - r.z0 + 1);
    float pa0 = (float)(r.along_x ? ty - r.z0 : tx - r.x0), ql0 = (float)(r.along_x ? tx - r.x0 : ty - r.z0);
    V3 g[3][3]; // [along][across]
    for(int i = 0; i < 3; i++) {
        for(int j = 0; j < 3; j++) {
            float q = ql0 + i * 0.5f, p = pa0 + j * 0.5f;
            float h = r.eave + r.rise * roof_f(shape, p, wa, q, wl);
            float ax = r.along_x ? tx * TILE + i * TILE / 2.0f : tx * TILE + j * TILE / 2.0f;
            float az = r.along_x ? ty * TILE + j * TILE / 2.0f : ty * TILE + i * TILE / 2.0f;
            g[i][j] = v3(ax, h, az);
        }
    }
    for(int i = 0; i < 2; i++) {
        for(int j = 0; j < 2; j++) {
            roof_tri(g[i][j], g[i + 1][j], g[i + 1][j + 1], rc);
            roof_tri(g[i][j], g[i + 1][j + 1], g[i][j + 1], rc);
        }
    }
    if(shape == ROOF_GABLED) {
        // Gable walls at the ends of the ridge.
        for(int e = 0; e < 2; e++) {
            bool end = r.along_x ? (e ? tx == r.x1 : tx == r.x0) : (e ? ty == r.z1 : ty == r.z0);
            if(!end) continue;
            int i = e ? 2 : 0;
            V3 n = r.along_x ? v3(e ? 1.0f : -1.0f, 0, 0) : v3(0, 0, e ? 1.0f : -1.0f);
            for(int j = 0; j < 2; j++) {
                V3 a = g[i][j], b = g[i][j + 1];
                mb_quad(v3(a.x, r.eave, a.z), v3(b.x, r.eave, b.z), b, a, n, fc, mat);
            }
        }
    }
    // A chimney now and then.
    uint32_t h = hash_xy(tx * 5 + 3, ty * 11 + 1);
    if(h % 5 == 0) {
        float cx = tx * TILE + 10 + h % 28, cz = ty * TILE + 10 + (h >> 8) % 28;
        mb_box(v3(cx - 2, r.eave, cz - 2), v3(cx + 2, r.top + 6, cz + 2), col(0.5f, 0.3f, 0.24f), MAT_BRICK);
    }
}

static void edge_walls(int tx, int ty) {
    uint8_t t = tl(tx, ty);
    float rs[9];
    if(t == T_BUILDING && roof_samples(tx, ty, rs)) return; // real_building() draws its own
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
            c = facade_of(tx, ty, &mat);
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
        if(!junction(tx + NX[d], ty + NZ[d]) || junction(tx, ty) || !junction_lights(tx + NX[d], ty + NZ[d])) continue;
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

// --- Buildings as they really are (Berlin's 3D model) --------------------------------------------------

// Roof height (units) at grid point (row i, column j) of a tile, or -1 if it has no real roof.
static float sample_at(int tx, int ty, int i, int j) {
    float rs[9];
    if(!roof_samples(tx, ty, rs)) return -1;
    return rs[i * 3 + j] * HEIGHT_UNITS_PER_M;
}

// A tile of real building: its roof over a 3x3 grid of measured heights, and walls up to the roof
// line wherever the neighbour is lower (so gable ends and steps come out as they are).
static void real_building(int tx, int ty) {
    float rs[9];
    roof_samples(tx, ty, rs);
    float x0 = tx * TILE, z0 = ty * TILE;
    V3 p[3][3];
    for(int i = 0; i < 3; i++) {
        for(int j = 0; j < 3; j++) {
            float hh = rs[i * 3 + j] * HEIGHT_UNITS_PER_M;
            p[i][j] = v3(x0 + j * TILE / 2.0f, hh < 6 ? 6 : hh, z0 + i * TILE / 2.0f);
        }
    }
    Col rc = roof_colour(tx, ty);
    int mat;
    Col fc = facade_of(tx, ty, &mat);
    // Each quarter of the tile: a sloping roof between its four heights, unless they jump by more
    // than a roof could slope (a tower beside a lower wing), in which case it's steps: a flat
    // piece at each height with walls between them.
    const float STEP = 9 * HEIGHT_UNITS_PER_M;
    for(int i = 0; i < 2; i++) {
        for(int j = 0; j < 2; j++) {
            V3 c[4] = {p[i][j], p[i][j + 1], p[i + 1][j + 1], p[i + 1][j]};
            float lo = c[0].y, hi = c[0].y;
            for(int k = 1; k < 4; k++) {
                lo = c[k].y < lo ? c[k].y : lo;
                hi = c[k].y > hi ? c[k].y : hi;
            }
            if(hi - lo <= STEP) {
                roof_tri(c[0], c[1], c[2], rc);
                roof_tri(c[0], c[2], c[3], rc);
                continue;
            }
            float mx = (c[0].x + c[1].x) / 2, mz = (c[0].z + c[3].z) / 2;
            float sx0[4] = {c[0].x, mx, mx, c[0].x}, sx1[4] = {mx, c[1].x, c[1].x, mx};
            float sz0[4] = {c[0].z, c[0].z, mz, mz}, sz1[4] = {mz, mz, c[3].z, c[3].z};
            for(int k = 0; k < 4; k++) {
                float y = c[k].y;
                mb_quad(v3(sx0[k], y, sz0[k]), v3(sx0[k], y, sz1[k]), v3(sx1[k], y, sz1[k]), v3(sx1[k], y, sz0[k]), v3(0, 1, 0), rc, MAT_ROOF);
            }
            // Walls between neighbouring pieces at different heights (0-1 and 3-2 share x = mx,
            // 0-3 and 1-2 share z = mz).
            static const int PAIRS[4][2] = {{0, 1}, {3, 2}, {0, 3}, {1, 2}};
            for(int k = 0; k < 4; k++) {
                float ya = c[PAIRS[k][0]].y, yb = c[PAIRS[k][1]].y;
                if(m_abs(ya - yb) < 0.5f) continue;
                float top = ya > yb ? ya : yb, bot = ya > yb ? yb : ya;
                if(k < 2) {
                    float z0w = k == 0 ? c[0].z : mz, z1w = k == 0 ? mz : c[3].z;
                    mb_quad(v3(mx, bot, z0w), v3(mx, bot, z1w), v3(mx, top, z1w), v3(mx, top, z0w), v3(ya > yb ? 1.0f : -1.0f, 0, 0), fc, mat);
                } else {
                    float x0w = k == 2 ? c[0].x : mx, x1w = k == 2 ? mx : c[1].x;
                    mb_quad(v3(x0w, bot, mz), v3(x1w, bot, mz), v3(x1w, top, mz), v3(x0w, top, mz), v3(0, 0, ya > yb ? 1.0f : -1.0f), fc, mat);
                }
            }
        }
    }
    // Each side: our three edge points, and what's below them on the other side.
    static const int SIDE[4][3][2] = {
        {{0, 0}, {0, 1}, {0, 2}}, {{0, 2}, {1, 2}, {2, 2}}, {{2, 0}, {2, 1}, {2, 2}}, {{0, 0}, {1, 0}, {2, 0}}};
    static const int OPP[4] = {2, 3, 0, 1};
    for(int d = 0; d < 4; d++) {
        int nx = tx + NX[d], ny = ty + NZ[d];
        uint8_t nt = tl(nx, ny);
        float lo[3];
        for(int k = 0; k < 3; k++) {
            if(nt == T_BUILDING) {
                const int* q = SIDE[OPP[d]][k];
                float sh = sample_at(nx, ny, q[0], q[1]);
                lo[k] = sh >= 0 ? sh : top_at(nx, ny);
            } else {
                lo[k] = nt == T_WATER ? H_BED : tile_ground(nt);
            }
        }
        V3 n = v3(NX[d], 0, NZ[d]);
        for(int k = 0; k < 2; k++) {
            V3 a = p[SIDE[d][k][0]][SIDE[d][k][1]], b = p[SIDE[d][k + 1][0]][SIDE[d][k + 1][1]];
            // A step along the edge: two flat-topped halves, matching the roof pieces.
            int halves = m_abs(a.y - b.y) > STEP ? 2 : 1;
            for(int hf = 0; hf < halves; hf++) {
                V3 ea = a, eb = b;
                float la = lo[k], lb = lo[k + 1];
                if(halves == 2) {
                    V3 m = v3((a.x + b.x) / 2, 0, (a.z + b.z) / 2);
                    float lm = (lo[k] + lo[k + 1]) / 2;
                    if(hf == 0) {
                        eb = v3(m.x, a.y, m.z);
                        lb = lm;
                    } else {
                        ea = v3(m.x, b.y, m.z);
                        la = lm;
                    }
                }
                la = la < ea.y ? la : ea.y;
                lb = lb < eb.y ? lb : eb.y;
                if(la >= ea.y - 0.01f && lb >= eb.y - 0.01f) continue;
                mb_quad(v3(ea.x, la, ea.z), v3(eb.x, lb, eb.z), eb, ea, n, fc, mat);
            }
        }
    }
    // A flat roof gets a parapet round its open edges.
    float hi = rs[0], lw = rs[0];
    for(int i = 1; i < 9; i++) {
        hi = rs[i] > hi ? rs[i] : hi;
        lw = rs[i] < lw ? rs[i] : lw;
    }
    if(hi - lw < 0.6f) {
        float rh = p[1][1].y, x = x0 + TILE / 2.0f, z = z0 + TILE / 2.0f;
        for(int d = 0; d < 4; d++) {
            if(top_at(tx + NX[d], ty + NZ[d]) >= rh - 0.5f) continue;
            float ex = x + NX[d] * (TILE / 2.0f - 1.2f), ez = z + NZ[d] * (TILE / 2.0f - 1.2f);
            float hx = NX[d] ? 1.2f : TILE / 2.0f, hz = NZ[d] ? 1.2f : TILE / 2.0f;
            mb_box(v3(ex - hx, rh, ez - hz), v3(ex + hx, rh + 3.5f, ez + hz), shade_col(rc), MAT_PLAIN);
        }
    }
}

// --- Street furniture, where OpenStreetMap has it -----------------------------------------------------

// A spot at the kerb (or against the wall on a pavement strip) and the way to the road.
static void kerb_spot(int tx, int ty, uint32_t h, float* x, float* z, float* dx, float* dz) {
    float cx = tx * TILE + TILE / 2.0f, cz = ty * TILE + TILE / 2.0f;
    bool road = lane(tl(tx, ty));
    for(int d = 0; d < 4; d++) {
        uint8_t n = tl(tx + NX[d], ty + NZ[d]);
        if(road ? !lane(n) : lane(n)) {
            // On a road tile: by the wall, facing in. On a pavement: at the kerb, facing the road.
            float o = road ? TILE / 2.0f - 4 : TILE / 2.0f - 6;
            float side = ((h >> 4) % 30) - 15.0f;
            *x = cx + NX[d] * o - NZ[d] * side;
            *z = cz + NZ[d] * o + NX[d] * side;
            *dx = road ? -NX[d] : NX[d];
            *dz = road ? -NZ[d] : NZ[d];
            return;
        }
    }
    *x = cx + ((h >> 4) % 24) - 12.0f;
    *z = cz + ((h >> 9) % 24) - 12.0f;
    *dx = 1;
    *dz = 0;
}

// The BVG stop: a pole with the green and yellow "H" sign, and a glass shelter.
static void bus_stop(float x, float z, float dx, float dz, float g) {
    Col pole = col(0.75f, 0.76f, 0.78f);
    mb_box(v3(x - 0.4f, g, z - 0.4f), v3(x + 0.4f, g + 14, z + 0.4f), pole, MAT_PLAIN);
    mb_cylinder(v3(x, g + 14, z), 2.2f, 2.2f, 0.5f, 10, col(0.98f, 0.82f, 0.1f), MAT_PLAIN, true);
    mb_box(v3(x - 1.2f, g + 14.6f, z - 1.2f), v3(x + 1.2f, g + 17, z + 1.2f), col(0.1f, 0.5f, 0.25f), MAT_PLAIN);
    // The shelter beside it, its back to the houses.
    float sx = x - dz * 12, sz = z + dx * 12, w = 9, d = 4;
    float ax = dx ? d : w, az = dx ? w : d;
    Col frame = col(0.3f, 0.32f, 0.34f);
    mb_box(v3(sx - ax, g + 8.5f, sz - az), v3(sx + ax, g + 9.2f, sz + az), frame, MAT_PLAIN);
    mb_box(v3(sx - ax - dx * d, g, sz - az - dz * d), v3(sx + ax - dx * d * 0.9f, g + 8.5f, sz + az - dz * d * 0.9f), col(1, 1, 1), MAT_GLASS);
    mb_box(v3(sx - ax * 0.8f, g + 2, sz - az * 0.8f), v3(sx + ax * 0.8f, g + 2.6f, sz + az * 0.8f), col(0.6f, 0.45f, 0.3f), MAT_PLAIN);
}

// A U-Bahn entrance: the blue "U" sign on a post, and steps going down behind railings.
static void ubahn(float x, float z, float dx, float dz, float g) {
    mb_box(v3(x - 0.5f, g, z - 0.5f), v3(x + 0.5f, g + 12, z + 0.5f), col(0.25f, 0.27f, 0.3f), MAT_PLAIN);
    mb_box(v3(x - 2.6f, g + 12, z - 2.6f), v3(x + 2.6f, g + 17.2f, z + 2.6f), col(0.1f, 0.3f, 0.75f), MAT_LIGHT);
    // The white U, on both faces.
    Col w = col(0.95f, 0.95f, 0.95f);
    for(int s = -1; s <= 1; s += 2) {
        float fx = x + (dz ? s * 2.7f : 0), fz = z + (dx ? s * 2.7f : 0);
        float ux = dz ? 0 : 1, uz = dz ? 1 : 0;
        mb_box(v3(fx - ux * 1.6f - 0.15f, g + 13, fz - uz * 1.6f - 0.15f), v3(fx - ux * 1.0f + 0.15f, g + 16.2f, fz - uz * 1.0f + 0.15f), w, MAT_LIGHT);
        mb_box(v3(fx + ux * 1.0f - 0.15f, g + 13, fz + uz * 1.0f - 0.15f), v3(fx + ux * 1.6f + 0.15f, g + 16.2f, fz + uz * 1.6f + 0.15f), w, MAT_LIGHT);
        mb_box(v3(fx - ux * 1.6f - 0.15f, g + 12.8f, fz - uz * 1.6f - 0.15f), v3(fx + ux * 1.6f + 0.15f, g + 13.5f, fz + uz * 1.6f + 0.15f), w, MAT_LIGHT);
    }
    // The stairwell: a dark opening with railings round three sides.
    float sx = x - dx * 8, sz = z - dz * 8, ax = dx ? 7 : 3.5f, az = dx ? 3.5f : 7;
    mb_quad(v3(sx - ax, g + 0.05f, sz - az), v3(sx - ax, g + 0.05f, sz + az), v3(sx + ax, g + 0.05f, sz + az), v3(sx + ax, g + 0.05f, sz - az), v3(0, 1, 0), col(0.06f, 0.06f, 0.07f), MAT_PLAIN);
    // Steps going down, lighter at the top.
    for(int k = 0; k < 7; k++) {
        float o = -6 + k * 2, sh = 0.5f - k * 0.06f;
        float px = sx + dx * o, pz = sz + dz * o;
        mb_flat(px, g + 0.08f, pz, (dx ? az : ax) * 2 - 1, dx ? PI / 2 : 0, 0.8f, col(sh, sh, sh * 1.02f), MAT_PLAIN);
    }
    Col rail = col(0.2f, 0.3f, 0.25f);
    mb_box(v3(sx - ax, g + 3.2f, sz - az), v3(sx + ax, g + 3.6f, sz - az + 0.3f), rail, MAT_PLAIN);
    mb_box(v3(sx - ax, g + 3.2f, sz + az - 0.3f), v3(sx + ax, g + 3.6f, sz + az), rail, MAT_PLAIN);
}

// A Litfasssaeule: the round advertising column, dark green with a band of posters and a cap.
static void column(float x, float z, float g, uint32_t h) {
    Col green = col(0.14f, 0.3f, 0.2f);
    mb_cylinder(v3(x, g, z), 5, 5, 2, 10, green, MAT_PLAIN, false);
    static const Col POSTERS[4] = {{0.9f, 0.3f, 0.2f, 1}, {0.95f, 0.85f, 0.3f, 1}, {0.2f, 0.5f, 0.85f, 1}, {0.92f, 0.92f, 0.9f, 1}};
    mb_cylinder(v3(x, g + 2, z), 4.8f, 4.8f, 9, 10, POSTERS[h % 4], MAT_PLAIN, false);
    mb_cylinder(v3(x, g + 11, z), 5.4f, 3, 2.5f, 10, green, MAT_PLAIN, true);
}

static void bench(float x, float z, float dx, float dz, float g) {
    float ax = dz ? 3.5f : 1, az = dz ? 1 : 3.5f;
    Col wood = col(0.45f, 0.3f, 0.18f), iron = col(0.15f, 0.16f, 0.16f);
    mb_box(v3(x - ax, g + 1.3f, z - az), v3(x + ax, g + 1.7f, z + az), wood, MAT_PLAIN);
    mb_box(v3(x - ax - dx * 0.8f, g + 1.7f, z - az - dz * 0.8f), v3(x + ax - dx * 0.6f, g + 3.4f, z + az - dz * 0.6f), wood, MAT_PLAIN);
    mb_box(v3(x - ax * 0.9f, g, z - az * 0.9f), v3(x + ax * 0.9f, g + 1.3f, z + az * 0.9f), iron, MAT_PLAIN);
}

// Tram rails set into the road, along it.
static void tram_rails(int tx, int ty) {
    bool ew = lane(tl(tx - 1, ty)) && lane(tl(tx + 1, ty));
    bool ns = lane(tl(tx, ty - 1)) && lane(tl(tx, ty + 1));
    float x0 = tx * TILE, z0 = ty * TILE, y = 0.05f;
    Col steel = col(0.5f, 0.5f, 0.5f);
    for(int k = 0; k < 4; k++) {
        float o = TILE / 2.0f + (k < 2 ? -7 : 7) + (k & 1 ? 2.3f : -2.3f);
        if(ew || !ns) mb_flat(x0 + TILE / 2.0f, y, z0 + o, 0.35f, 0, TILE, steel, MAT_PLAIN);
        else mb_flat(x0 + o, y, z0 + TILE / 2.0f, 0.35f, PI / 2, TILE, steel, MAT_PLAIN);
    }
}

static void zebra(int tx, int ty) {
    bool ew = lane(tl(tx - 1, ty)) || lane(tl(tx + 1, ty));
    float cx = tx * TILE + TILE / 2.0f, cz = ty * TILE + TILE / 2.0f;
    Col paint = col(0.92f, 0.92f, 0.86f);
    for(int i = 0; i < 8; i++) {
        float o = -TILE / 2.0f + 4 + i * 5.6f;
        if(ew) mb_flat(cx, 0.04f, cz + o, 1.8f, 0, 12, paint, MAT_PLAIN);
        else mb_flat(cx + o, 0.04f, cz, 1.8f, PI / 2, 12, paint, MAT_PLAIN);
    }
}

static void furniture(int tx, int ty, uint32_t h) {
    uint8_t pr = tile_props(tx, ty), t = tl(tx, ty);
    float x, z, dx, dz;
    if(PROP_TRAM(pr) && lane(t)) tram_rails(tx, ty);
    // Real street trees: as many as OpenStreetMap has here (up to three).
    for(int k = 0; k < PROP_TREES(pr); k++) {
        uint32_t hk = hash_xy(tx * 13 + k * 7, ty * 17 + k * 3);
        kerb_spot(tx, ty, hk, &x, &z, &dx, &dz);
        tree(x, z, tile_ground(t) > H_FOOT - 0.01f || lane(t) ? H_FOOT : tile_ground(t), hk);
    }
    int f = PROP_FEATURE(pr);
    if(!f) return;
    kerb_spot(tx, ty, h, &x, &z, &dx, &dz);
    float g = lane(t) ? H_FOOT : tile_ground(t);
    switch(f) {
    case FEAT_BUS:
        bus_stop(x, z, dx, dz, g);
        break;
    case FEAT_UBAHN:
        ubahn(x, z, dx, dz, g);
        break;
    case FEAT_LAMP:
        lamp(x, z, dx, dz);
        break;
    case FEAT_BENCH:
        bench(x, z, dx, dz, g);
        break;
    case FEAT_COLUMN:
        column(x, z, g, h);
        break;
    case FEAT_ZEBRA:
        if(lane(t) && !junction(tx, ty)) zebra(tx, ty);
        break;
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
            if(t != T_BUILDING && t != T_WATER) furniture(tx, ty, h);
            float x = tx * TILE + TILE / 2.0f, z = ty * TILE + TILE / 2.0f;
            float rsamp[9];
            if(t == T_BUILDING && roof_samples(tx, ty, rsamp)) {
                real_building(tx, ty);
            } else if(t == T_BUILDING && roof_shape(tx, ty) != ROOF_FLAT) {
                pitched_roof(tx, ty);
            } else if(t == T_BUILDING) {
                float rh = roof_height(tx, ty);
                Col roof = roof_colour(tx, ty);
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
            } else if(t == T_PARK && h % 3 == 0 && !PROP_TREES(tile_props(tx, ty))) {
                tree(tx * TILE + 12 + (h >> 4) % 24, ty * TILE + 12 + (h >> 9) % 24, H_PARK, h);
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
