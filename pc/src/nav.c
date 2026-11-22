// GPS: a route over the streets to a waypoint you set on the city map, or to the mission
// objective, with turn-by-turn directions using the real street names.
//
// Routes are found with A* on a grid of 2 x 2 tile cells (about 28 m): fine enough to follow
// every street, coarse enough to cross the whole city in a moment. Cars prefer main roads, then
// side streets, and only cut across car parks and pavements when they have to.
#include "game.h"

#define CELL 2
#define NW (MAP_W / CELL)
#define NH (MAP_H / CELL)
#define MAX_PATH 12000
#define HEAP_MAX 700000
#define MAX_EXPAND 1600000
#define CELL_M (METRES_PER_TILE * CELL)

typedef struct {
    float f;
    int idx;
    uint8_t dir;
} Node;

static uint8_t state[NW * NH]; // (search stamp << 3) | direction we came from
static uint8_t stamp;
static Node heap[HEAP_MAX];
static int heap_n;
static int16_t path_x[MAX_PATH], path_y[MAX_PATH];
static int path_n, progress;

static bool active, arrived_msg;
static int kind; // NAV_*
static float dest_x, dest_y;
static float reroute_cd, mission_x, mission_y;
static bool auto_mission = true;
static int mode; // 0 car, 1 foot, 2 boat

static const int8_t DX8[8] = {1, 1, 0, -1, -1, -1, 0, 1};
static const int8_t DY8[8] = {0, 1, 1, 1, 0, -1, -1, -1};

// --- Costs -------------------------------------------------------------------------------------------------

// Cost to enter a cell (x10 per cell), 0 if it can't be used.
static int cell_cost(int cx, int cy) {
    if(cx < 0 || cy < 0 || cx >= NW || cy >= NH) return 0;
    int best = 0;
    for(int j = 0; j < CELL; j++) {
        for(int i = 0; i < CELL; i++) {
            uint8_t t = map_tile(cx * CELL + i, cy * CELL + j);
            int c = 0;
            if(mode == 2) {
                c = t == T_WATER ? 10 : 0;
            } else if(mode == 1) {
                c = tile_walkable(t) ? (t == T_FOOT || t == T_PARK ? 10 : 12) : 0;
            } else if(t == T_ROAD) {
                c = 10;
            } else if(t == T_STREET) {
                c = 13;
            } else if(t == T_FOOT || t == T_LOT || t == T_APRON || t == T_RUNWAY || t == T_SAND) {
                c = 60;
            } else if(t == T_PARK || t == T_RAIL) {
                c = 150;
            }
            if(c && (!best || c < best)) best = c;
        }
    }
    return best;
}

// --- The search ---------------------------------------------------------------------------------------

static void heap_push(float f, int idx, uint8_t dir) {
    if(heap_n >= HEAP_MAX) return;
    int i = heap_n++;
    while(i > 0) {
        int p = (i - 1) / 2;
        if(heap[p].f <= f) break;
        heap[i] = heap[p];
        i = p;
    }
    heap[i].f = f;
    heap[i].idx = idx;
    heap[i].dir = dir;
}

static Node heap_pop(void) {
    Node top = heap[0], last = heap[--heap_n];
    int i = 0;
    for(;;) {
        int c = i * 2 + 1;
        if(c >= heap_n) break;
        if(c + 1 < heap_n && heap[c + 1].f < heap[c].f) c++;
        if(heap[c].f >= last.f) break;
        heap[i] = heap[c];
        i = c;
    }
    heap[i] = last;
    return top;
}

static float octile(int ax, int ay, int bx, int by) {
    int dx = ax > bx ? ax - bx : bx - ax, dy = ay > by ? ay - by : by - ay;
    int lo = dx < dy ? dx : dy, hi = dx < dy ? dy : dx;
    return (hi - lo) * 10.0f + lo * 14.14f;
}

// The nearest usable cell to a map point.
static bool usable_cell(float x, float y, int* ox, int* oy) {
    int cx = (int)(x / TILE) / CELL, cy = (int)(y / TILE) / CELL;
    for(int r = 0; r < 25; r++) {
        for(int dy = -r; dy <= r; dy++) {
            for(int dx = -r; dx <= r; dx++) {
                if(dx != -r && dx != r && dy != -r && dy != r) continue;
                if(cell_cost(cx + dx, cy + dy)) {
                    *ox = cx + dx;
                    *oy = cy + dy;
                    return true;
                }
            }
        }
    }
    return false;
}

// g values are kept in the heap entries; each cell is settled the first time it's popped.

static bool search(int sx, int sy, int gx, int gy) {
    if(++stamp >= 32) {
        mem_set(state, 0, sizeof(state));
        stamp = 1;
    }
    heap_n = 0;
    // The heap holds f = g + h*w; g is recovered as f - h*w when popped.
    const float w = 1.25f;
    heap_push(octile(sx, sy, gx, gy) * w, sy * NW + sx, 7);
    int expanded = 0;
    while(heap_n > 0 && expanded < MAX_EXPAND) {
        Node n = heap_pop();
        if((state[n.idx] >> 3) == stamp) continue;
        state[n.idx] = (uint8_t)((stamp << 3) | n.dir);
        expanded++;
        int x = n.idx % NW, y = n.idx / NW;
        if(x == gx && y == gy) break;
        float g = n.f - octile(x, y, gx, gy) * w;
        for(int d = 0; d < 8; d++) {
            int nx = x + DX8[d], ny = y + DY8[d];
            if(nx < 0 || ny < 0 || nx >= NW || ny >= NH) continue;
            int nidx = ny * NW + nx;
            if((state[nidx] >> 3) == stamp) continue;
            int c = cell_cost(nx, ny);
            if(!c) continue;
            if(d & 1) {
                // Diagonal: both corners must be open, so routes don't cut through buildings.
                if(!cell_cost(x + DX8[d], y) || !cell_cost(x, y + DY8[d])) continue;
                c = c * 1414 / 1000;
            }
            heap_push(g + c + octile(nx, ny, gx, gy) * w, nidx, (uint8_t)d);
        }
    }
    if((state[gy * NW + gx] >> 3) != stamp) return false;
    // Walk back from the goal.
    int x = gx, y = gy, n = 0;
    while(n < MAX_PATH) {
        path_x[n] = (int16_t)x;
        path_y[n] = (int16_t)y;
        n++;
        if(x == sx && y == sy) break;
        int d = state[y * NW + x] & 7;
        x -= DX8[d];
        y -= DY8[d];
    }
    // Reverse so the path runs from the start.
    for(int i = 0; i < n / 2; i++) {
        int16_t t = path_x[i];
        path_x[i] = path_x[n - 1 - i];
        path_x[n - 1 - i] = t;
        t = path_y[i];
        path_y[i] = path_y[n - 1 - i];
        path_y[n - 1 - i] = t;
    }
    path_n = n;
    progress = 0;
    return true;
}

static int travel_mode(void) {
    if(G.p.car < 0) return 1;
    return car_is_boat(&G.cars[G.p.car]) ? 2 : 0;
}

static bool route(void) {
    mode = travel_mode();
    int sx, sy, gx, gy;
    path_n = 0;
    if(!usable_cell(G.p.x, G.p.y, &sx, &sy) || !usable_cell(dest_x, dest_y, &gx, &gy)) return false;
    return search(sx, sy, gx, gy);
}

// --- Public ---------------------------------------------------------------------------------------------------

void nav_set(float x, float y, int k) {
    active = true;
    kind = k;
    dest_x = x;
    dest_y = y;
    arrived_msg = false;
    reroute_cd = 0;
    if(!route()) {
        if(k == NAV_WAYPOINT) show_msg("No route there");
    }
}

void nav_clear(void) {
    active = false;
    path_n = 0;
}

bool nav_active(int* k, float* x, float* y) {
    if(!active) return false;
    if(k) *k = kind;
    if(x) *x = dest_x;
    if(y) *y = dest_y;
    return true;
}

void nav_set_auto(bool on) {
    auto_mission = on;
    if(!on && active && kind == NAV_MISSION) nav_clear();
}

bool nav_auto(void) {
    return auto_mission;
}

static float cell_wx(int cx) {
    return (cx * CELL + CELL / 2.0f) * TILE;
}

void nav_update(float dt) {
    // Follow the mission objective unless you've set your own waypoint.
    bool mission = G.mode == MODE_STORY && G.has_target && auto_mission;
    if(mission && (!active || kind == NAV_MISSION)) {
        float dx = G.tx - mission_x, dy = G.ty - mission_y;
        if(!active || dx * dx + dy * dy > (6 * CELL * TILE) * (6 * CELL * TILE)) {
            if(reroute_cd <= 0 || !active) {
                mission_x = G.tx;
                mission_y = G.ty;
                nav_set(G.tx, G.ty, NAV_MISSION);
                reroute_cd = 1.5f;
            }
        }
    } else if(active && kind == NAV_MISSION) {
        nav_clear();
    }
    if(reroute_cd > 0) reroute_cd -= dt;
    if(!active) return;
    // Arrived?
    float ddx = dest_x - G.p.x, ddy = dest_y - G.p.y;
    if(ddx * ddx + ddy * ddy < (3 * CELL * TILE) * (3 * CELL * TILE)) {
        if(kind == NAV_WAYPOINT) {
            show_msg("You have arrived");
            sfx_pickup();
            nav_clear();
        }
        return;
    }
    if(mode != travel_mode() && reroute_cd <= 0) {
        route();
        reroute_cd = 1;
        return;
    }
    if(!path_n) {
        if(reroute_cd <= 0) {
            route();
            reroute_cd = 2;
        }
        return;
    }
    // Where along the route are we? Look a little ahead of the last place.
    int pcx = (int)(G.p.x / TILE) / CELL, pcy = (int)(G.p.y / TILE) / CELL;
    int best = progress, best_d = 1 << 30;
    int end = progress + 80 < path_n ? progress + 80 : path_n;
    for(int i = progress; i < end; i++) {
        int dx = path_x[i] - pcx, dy = path_y[i] - pcy, d = dx * dx + dy * dy;
        if(d < best_d) {
            best_d = d;
            best = i;
        }
    }
    progress = best;
    if(best_d > 5 * 5 && reroute_cd <= 0) {
        route(); // off the route: find a new one from here
        reroute_cd = 1.5f;
    }
}

int nav_path(int* from, const int16_t** xs, const int16_t** ys) {
    *from = progress;
    *xs = path_x;
    *ys = path_y;
    return active ? path_n : 0;
}

float nav_cell_x(int cx) {
    return cell_wx(cx);
}

static float heading_at(int a, int b) {
    if(a < 0) a = 0;
    if(b >= path_n) b = path_n - 1;
    return m_atan2((float)(path_y[b] - path_y[a]), (float)(path_x[b] - path_x[a]));
}

static const char* name_near_cell(int k) {
    for(int j = 0; j < 6 && k + j < path_n; j++) {
        int tx = path_x[k + j] * CELL, ty = path_y[k + j] * CELL;
        for(int i = 0; i < CELL * CELL; i++) {
            const char* n = street_name(tx + i % CELL, ty + i / CELL);
            if(n[0]) return n;
        }
    }
    return "";
}

// The next instruction: turn (NAV_LEFT, NAV_RIGHT, NAV_STRAIGHT or NAV_ARRIVE), how far it is,
// and the street to turn into.
int nav_next(float* metres, const char** street, float* total_m) {
    *metres = 0;
    *street = "";
    *total_m = 0;
    if(!active || path_n < 2) return NAV_NONE;
    float dist = 0, turn_at = -1;
    int turn = NAV_ARRIVE, k = progress + 1;
    for(; k < path_n; k++) {
        int dx = path_x[k] - path_x[k - 1], dy = path_y[k] - path_y[k - 1];
        dist += (dx && dy) ? CELL_M * 1.414f : CELL_M;
        if(turn_at < 0 && k > progress + 2 && k + 4 < path_n) {
            float before = heading_at(k - 4, k), after = heading_at(k, k + 4);
            float d = m_wrap_angle(after - before);
            if(m_abs(d) > 0.75f) {
                turn_at = dist;
                turn = d > 0 ? NAV_RIGHT : NAV_LEFT;
                *street = name_near_cell(k + 2);
            }
        }
    }
    *total_m = dist;
    *metres = turn_at < 0 ? dist : turn_at;
    return turn;
}
