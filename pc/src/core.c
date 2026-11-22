// Maths, strings and the Berlin map, with no C library.
#include "game.h"

// --- Maths ---------------------------------------------------------------------------------------------

float m_sqrt(float x) {
    return x > 0 ? __builtin_sqrtf(x) : 0;
}

float m_abs(float x) {
    return x < 0 ? -x : x;
}

float m_clamp(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

float m_wrap_angle(float a) {
    if(a > 4 * PI || a < -4 * PI) a -= 2 * PI * (float)(long)(a / (2 * PI));
    while(a > PI) a -= 2 * PI;
    while(a < -PI) a += 2 * PI;
    return a;
}

// sin on -pi..pi: a 7th-order odd polynomial, good to about 1e-4.
float m_sin(float a) {
    a = m_wrap_angle(a);
    // Fold into -pi/2..pi/2.
    if(a > PI / 2) a = PI - a;
    if(a < -PI / 2) a = -PI - a;
    float a2 = a * a;
    return a * (1.0f - a2 * (1.0f / 6 - a2 * (1.0f / 120 - a2 / 5040)));
}

float m_cos(float a) {
    return m_sin(a + PI / 2);
}

float m_atan2(float y, float x) {
    if(x == 0 && y == 0) return 0;
    float ax = m_abs(x), ay = m_abs(y);
    float t = ax > ay ? ay / ax : ax / ay;
    float t2 = t * t;
    float r = ((-0.0464964749f * t2 + 0.15931422f) * t2 - 0.327622764f) * t2 * t + t;
    if(ay > ax) r = PI / 2 - r;
    if(x < 0) r = PI - r;
    return y < 0 ? -r : r;
}

static uint32_t rng_state = 0x12345678;

uint32_t rng(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

float rngf(void) {
    return (rng() >> 8) * (1.0f / 16777216.0f);
}

int rng_range(int lo, int hi) {
    return lo + (int)(rng() % (uint32_t)(hi - lo + 1));
}

void rng_seed(uint32_t s) {
    rng_state = s ? s : 1;
}

// --- Memory and strings --------------------------------------------------------------------------------

void mem_set(void* d, int v, size_t n) {
    uint8_t* p = d;
    while(n--) *p++ = (uint8_t)v;
}

void mem_copy(void* d, const void* s, size_t n) {
    uint8_t* p = d;
    const uint8_t* q = s;
    while(n--) *p++ = *q++;
}

// The compiler may call these for struct copies and zeroing. Only the web build (no C library)
// needs them; LLVM never turns the body of a function named memset into a call to memset.
#ifdef GTF_FREESTANDING
void* memset(void* d, int v, size_t n) {
    mem_set(d, v, n);
    return d;
}

void* memcpy(void* d, const void* s, size_t n) {
    mem_copy(d, s, n);
    return d;
}
#endif

int str_len(const char* s) {
    int n = 0;
    while(s && s[n]) n++;
    return n;
}

bool str_eq(const char* a, const char* b) {
    while(*a && *a == *b) a++, b++;
    return *a == *b;
}

char* str_cat(char* dst, const char* s) {
    while(*dst) dst++;
    while(*s) *dst++ = *s++;
    *dst = 0;
    return dst;
}

char* fmt_int(char* buf, long v) {
    char tmp[24];
    int n = 0;
    bool neg = v < 0;
    unsigned long u = neg ? (unsigned long)(-v) : (unsigned long)v;
    do {
        tmp[n++] = (char)('0' + u % 10);
        u /= 10;
    } while(u);
    if(neg) *buf++ = '-';
    while(n) *buf++ = tmp[--n];
    *buf = 0;
    return buf;
}

char* fmt_money(char* buf, long v) {
    char digits[24];
    fmt_int(digits, v < 0 ? -v : v);
    int n = str_len(digits);
    if(v < 0) *buf++ = '-';
    *buf++ = '$';
    for(int i = 0; i < n; i++) {
        *buf++ = digits[i];
        if((n - 1 - i) % 3 == 0 && i < n - 1) *buf++ = ',';
    }
    *buf = 0;
    return buf;
}

// --- The Berlin map -------------------------------------------------------------------------------------
// pc/data/*.z (see pc/tools/gen_city.py), each deflate-packed: one byte per tile for the ground,
// building heights, facades, roofs and street furniture; the street names per tile (32x32 chunks
// of (run, u16) triples, kept packed and unpacked a chunk at a time); and the names themselves.

extern const uint8_t asset_tiles[], asset_heights[], asset_style[], asset_roof[], asset_props[], asset_names[],
    asset_streets[], asset_shape[];
extern const uint32_t asset_tiles_size, asset_heights_size, asset_style_size, asset_roof_size, asset_props_size,
    asset_names_size, asset_streets_size, asset_shape_size;

long unpack_z(const uint8_t* file, uint32_t size, uint8_t* out, uint32_t out_len); // inflate.c

static uint8_t tiles[MAP_H][MAP_W];
static uint8_t heights[MAP_H][MAP_W]; // metres / 2
static uint8_t styles[MAP_H][MAP_W];
static uint8_t roofs[MAP_H][MAP_W];
static uint8_t props[MAP_H][MAP_W];
static uint8_t names_rle[4 << 20];
static uint8_t shapes[10 << 20]; // per building tile: 9 roof heights (3D model), roof colour (photos)
#define SHAPE_ENTRY 11
static bool have_shapes;

static uint32_t u32_at(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Street names: kept packed, one chunk unpacked at a time when asked.
#define MAX_STREETS 16000
static char street_text[262144];
static const char* streets[MAX_STREETS];
static int street_count;

static bool load_streets(void) {
    long n = unpack_z(asset_streets, asset_streets_size, (uint8_t*)street_text, sizeof(street_text) - 1);
    if(n < 0) return false;
    street_text[n] = 0;
    streets[0] = "";
    street_count = 1;
    char* p = street_text;
    while(*p && street_count < MAX_STREETS) {
        streets[street_count++] = p;
        while(*p && *p != '\n') p++;
        if(*p) *p++ = 0;
    }
    return true;
}

const char* street_name(int tx, int ty) {
    static int cached = -1;
    static uint16_t chunk[MAP_CHUNK * MAP_CHUNK];
    if(tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return "";
    const int cw = MAP_W / MAP_CHUNK;
    int k = (ty / MAP_CHUNK) * cw + tx / MAP_CHUNK;
    if(k != cached) {
        const uint8_t* m = names_rle;
        uint32_t start = u32_at(m + 10 + 4 * k), end = u32_at(m + 10 + 4 * (k + 1));
        int t = 0;
        for(uint32_t i = start; i + 2 < end && t < MAP_CHUNK * MAP_CHUNK; i += 3) {
            uint16_t v = (uint16_t)(m[i + 1] | (m[i + 2] << 8));
            for(int r = 0; r < m[i] && t < MAP_CHUNK * MAP_CHUNK; r++) chunk[t++] = v;
        }
        cached = k;
    }
    int id = chunk[(ty % MAP_CHUNK) * MAP_CHUNK + tx % MAP_CHUNK];
    return id < street_count ? streets[id] : "";
}

static bool layer(const uint8_t* file, uint32_t size, uint8_t (*out)[MAP_W]) {
    return unpack_z(file, size, &out[0][0], MAP_W * MAP_H) == MAP_W * MAP_H;
}

bool map_load(void) {
    if(!layer(asset_tiles, asset_tiles_size, tiles) || !layer(asset_heights, asset_heights_size, heights) ||
       !layer(asset_style, asset_style_size, styles) || !layer(asset_roof, asset_roof_size, roofs) ||
       !layer(asset_props, asset_props_size, props)) {
        return false;
    }
    long n = unpack_z(asset_names, asset_names_size, names_rle, sizeof(names_rle));
    if(n < 10 || names_rle[0] != 'G' || names_rle[3] != 'N') return false;
    int w = names_rle[4] | (names_rle[5] << 8), h = names_rle[6] | (names_rle[7] << 8);
    if(w != MAP_W || h != MAP_H) return false;
    long sn = unpack_z(asset_shape, asset_shape_size, shapes, sizeof(shapes));
    have_shapes = sn > 10 && shapes[0] == 'G' && shapes[3] == 'S';
    return load_streets();
}

// A building tile's entry in shape.z (9 roof heights, then its roof colour), or NULL.
static const uint8_t* shape_entry(int tx, int ty) {
    if(!have_shapes || tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H || tiles[ty][tx] != T_BUILDING) return NULL;
    // A few chunks' worth of "where is each tile's entry", built on demand.
    enum { SLOTS = 12 };
    static int chunk_of[SLOTS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    static uint32_t entry[SLOTS][MAP_CHUNK * MAP_CHUNK];
    static int next;
    const int cw = MAP_W / MAP_CHUNK;
    int k = (ty / MAP_CHUNK) * cw + tx / MAP_CHUNK, slot = -1;
    for(int i = 0; i < SLOTS; i++) {
        if(chunk_of[i] == k) slot = i;
    }
    if(slot < 0) {
        slot = next;
        next = (next + 1) % SLOTS;
        chunk_of[slot] = k;
        uint32_t at = u32_at(shapes + 10 + 4 * k);
        int bx = (tx / MAP_CHUNK) * MAP_CHUNK, by = (ty / MAP_CHUNK) * MAP_CHUNK;
        for(int t = 0; t < MAP_CHUNK * MAP_CHUNK; t++) {
            if(tiles[by + t / MAP_CHUNK][bx + t % MAP_CHUNK] == T_BUILDING) {
                entry[slot][t] = at;
                at += SHAPE_ENTRY;
            } else {
                entry[slot][t] = 0;
            }
        }
    }
    return shapes + entry[slot][(ty % MAP_CHUNK) * MAP_CHUNK + tx % MAP_CHUNK];
}

// The real roof over a building tile: 3x3 heights above the ground in metres, rows north to
// south, columns west to east. False where the 3D model has nothing.
bool roof_samples(int tx, int ty, float out[9]) {
    const uint8_t* p = shape_entry(tx, ty);
    if(!p || !p[4]) return false;
    for(int i = 0; i < 9; i++) out[i] = p[i] <= 200 ? p[i] * 0.5f : 100 + (p[i] - 200) * 3.0f;
    return true;
}

// The real colour of a building tile's roof, from the aerial photos (0..1); false if unknown.
bool roof_photo(int tx, int ty, float rgb[3]) {
    const uint8_t* p = shape_entry(tx, ty);
    if(!p) return false;
    int v = p[9] | (p[10] << 8);
    if(!v) return false;
    rgb[0] = ((v >> 11) & 31) / 31.0f;
    rgb[1] = ((v >> 5) & 63) / 63.0f;
    rgb[2] = (v & 31) / 31.0f;
    return true;
}

uint8_t tile_style(int tx, int ty) {
    return (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) ? 0 : styles[ty][tx];
}

uint8_t tile_roof(int tx, int ty) {
    return (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) ? 0 : roofs[ty][tx];
}

uint8_t tile_props(int tx, int ty) {
    return (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) ? 0 : props[ty][tx];
}

uint8_t map_tile(int tx, int ty) {
    if(tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return T_WATER;
    return tiles[ty][tx];
}

uint32_t hash_xy(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float building_metres(int tx, int ty) {
    if(tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H || tiles[ty][tx] != T_BUILDING) return 0;
    return heights[ty][tx] * 2.0f;
}

bool place_xy(const char* name, float* x, float* y) {
    for(int i = 0; i < GTF_LANDMARK_COUNT; i++) {
        if(str_eq(gtf_landmarks[i].name, name)) {
            *x = PTX(gtf_landmarks[i]) * TILE + TILE / 2.0f;
            *y = PTY(gtf_landmarks[i]) * TILE + TILE / 2.0f;
            return true;
        }
    }
    for(int i = 0; i < GTF_DISTRICT_COUNT; i++) {
        if(str_eq(gtf_districts[i].name, name)) {
            *x = PTX(gtf_districts[i]) * TILE + TILE / 2.0f;
            *y = PTY(gtf_districts[i]) * TILE + TILE / 2.0f;
            return true;
        }
    }
    for(int i = 0; i < GTF_PIER_COUNT; i++) {
        if(str_eq(gtf_piers[i].name, name)) {
            *x = PTX(gtf_piers[i]) * TILE + TILE / 2.0f;
            *y = PTY(gtf_piers[i]) * TILE + TILE / 2.0f;
            return true;
        }
    }
    return false;
}

const char* district_at(float x, float y) {
    int tx = (int)x / TILE, ty = (int)y / TILE;
    const char* best = NULL;
    int best_d = 1 << 30;
    for(int i = 0; i < GTF_DISTRICT_COUNT; i++) {
        int dx = PTX(gtf_districts[i]) - tx, dy = PTY(gtf_districts[i]) - ty;
        int d = dx * dx + dy * dy;
        if(d < best_d) {
            best_d = d;
            best = gtf_districts[i].name;
        }
    }
    return best;
}

// The centre of the nearest tile of one of the wanted types, searching outwards in rings.
bool nearest_tile(float x, float y, int radius, uint16_t want_mask, float* ox, float* oy) {
    int cx = (int)x / TILE, cy = (int)y / TILE;
    for(int r = 0; r <= radius; r++) {
        for(int dy = -r; dy <= r; dy++) {
            for(int dx = -r; dx <= r; dx++) {
                if(dx != -r && dx != r && dy != -r && dy != r) continue;
                if(want_mask & TM(map_tile(cx + dx, cy + dy))) {
                    *ox = (cx + dx) * TILE + TILE / 2.0f;
                    *oy = (cy + dy) * TILE + TILE / 2.0f;
                    return true;
                }
            }
        }
    }
    return false;
}

// --- Junctions and traffic lights --------------------------------------------------------------------

static bool lane_tile(int tx, int ty) {
    uint8_t t = map_tile(tx, ty);
    return t == T_ROAD || t == T_STREET;
}

// How far the road runs through this tile along one axis (capped), so a wide road isn't
// mistaken for a crossing.
static int lane_run(int tx, int ty, int dx, int dy) {
    int n = 1;
    for(int k = 1; k <= 4 && lane_tile(tx + dx * k, ty + dy * k); k++) n++;
    for(int k = 1; k <= 4 && lane_tile(tx - dx * k, ty - dy * k); k++) n++;
    return n;
}

// A road tile where two streets cross: the road carries on both ways for a good distance.
bool junction(int tx, int ty) {
    if(!lane_tile(tx, ty)) return false;
    return lane_run(tx, ty, 1, 0) >= 5 && lane_run(tx, ty, 0, 1) >= 5;
}

// Does this junction have traffic lights? Yes if OpenStreetMap has signals on it or right by it.
bool junction_lights(int tx, int ty) {
    int ax = tx, ay = ty, bx = tx, by = ty;
    for(int k = 0; k < 6 && junction(ax - 1, ay); k++) ax--;
    for(int k = 0; k < 6 && junction(ax, ay - 1); k++) ay--;
    for(int k = 0; k < 6 && junction(bx + 1, by); k++) bx++;
    for(int k = 0; k < 6 && junction(bx, by + 1); k++) by++;
    for(int y = ay - 2; y <= by + 2; y++) {
        for(int x = ax - 2; x <= bx + 2; x++) {
            if(PROP_FEATURE(tile_props(x, y)) == FEAT_SIGNAL) return true;
        }
    }
    return false;
}

// Each junction runs its own cycle: east-west green, amber, all red, then north-south.
// d is the direction traffic is heading (0 north, 1 east, 2 south, 3 west).
int light_state(int tx, int ty, int d) {
    // All the tiles of one junction share the cycle of its top-left tile.
    int ax = tx, ay = ty;
    for(int k = 0; k < 6 && junction(ax - 1, ay); k++) ax--;
    for(int k = 0; k < 6 && junction(ax, ay - 1); k++) ay--;
    const float cycle = 24;
    float t = G.time + (float)(hash_xy(ax, ay) % 240) / 10.0f;
    t -= cycle * (float)(long)(t / cycle);
    bool ew = d == 1 || d == 3;
    float u = t - (ew ? 0 : cycle / 2);
    if(u < 0) u += cycle;
    if(u < 8) return LIGHT_GREEN;
    if(u < 10) return LIGHT_AMBER;
    return LIGHT_RED; // then 2 seconds of red both ways while the junction clears
}
