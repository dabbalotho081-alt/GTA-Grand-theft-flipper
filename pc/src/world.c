// The living city: the player, traffic, pedestrians, police, weapons and explosions.
#include "game.h"
#include "render3d.h"

#define WALK_SPEED 23.0f
#define RUN_SPEED 35.0f
#define PED_SPEED 9.0f
#define FLEE_SPEED 24.0f
#define CAR_RADIUS 7.0f
#define ENTER_RANGE 18.0f
#define SPAWN_MIN 380.0f
#define SPAWN_MAX 560.0f
#define DESPAWN 740.0f
#define TRAFFIC 22
#define CROWD 40

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};

typedef struct {
    float damage, delay, speed, spread;
    int pellets, ammo_pickup;
    const char* name;
} WeaponDef;

static const WeaponDef WEAPONS[W_COUNT] = {
    {30, 0.45f, 0, 0, 0, 0, "Fists"},
    {34, 0.32f, 460, 0.04f, 1, 30, "Pistol"},
    {20, 0.09f, 480, 0.09f, 1, 90, "SMG"},
    {18, 0.85f, 420, 0.16f, 6, 16, "Shotgun"},
    {0, 1.1f, 260, 0.0f, 1, 4, "Rockets"},
};

const char* weapon_name(int w) {
    return WEAPONS[w].name;
}

static float dist2(float ax, float ay, float bx, float by) {
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

static bool car_solid_tile(uint8_t t, bool boat) {
    if(boat) return t != T_WATER;
    return t == T_BUILDING || t == T_WATER || t == T_FOREST;
}

bool car_is_boat(const Car* c) {
    return gtf_car_models[c->model].kind == GTF_KIND_BOAT;
}

void show_msg(const char* text) {
    int n = 0;
    while(text[n] && n < 63) {
        G.msg[n] = text[n];
        n++;
    }
    G.msg[n] = 0;
    G.msg_time = 3.5f;
}

void particle(uint8_t type, float x, float y, float vx, float vy, float life) {
    int slot = -1;
    float oldest = 1e9f;
    for(int i = 0; i < MAX_PARTS; i++) {
        if(!G.parts[i].active) {
            slot = i;
            break;
        }
        if(G.parts[i].life < oldest) {
            oldest = G.parts[i].life;
            slot = i;
        }
    }
    Particle* p = &G.parts[slot];
    p->active = true;
    p->type = type;
    p->x = x;
    p->y = y;
    p->vx = vx;
    p->vy = vy;
    p->life = p->max = life;
}

// --- Wanted level -------------------------------------------------------------------------------------

void set_wanted(int stars) {
    if(stars < 0) stars = 0;
    if(stars > 5) stars = 5;
    G.p.wanted = stars;
    G.p.wanted_cool = 0;
    sfx_siren(stars > 0);
}

void add_wanted(int stars) {
    int s = G.p.wanted + stars;
    if(s > 5) s = 5;
    if(s > G.p.wanted) set_wanted(s);
    G.p.wanted_cool = 0;
}

// --- Spawning ------------------------------------------------------------------------------------------------

static int free_car_slot(void) {
    for(int i = 0; i < MAX_CARS; i++) {
        if(!G.cars[i].active) return i;
    }
    // Reuse the furthest empty car.
    int best = -1;
    float far = 0;
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(i == G.p.car || c->mission || c->driver == DRIVER_COP) continue;
        float d = dist2(c->x, c->y, G.p.x, G.p.y);
        if(d > far) {
            far = d;
            best = i;
        }
    }
    return best;
}

int car_spawn(uint8_t model, float x, float y, float a, uint8_t driver) {
    int i = free_car_slot();
    if(i < 0) return -1;
    Car* c = &G.cars[i];
    mem_set(c, 0, sizeof(*c));
    c->active = true;
    c->x = x;
    c->y = y;
    c->a = a;
    c->model = model;
    c->color = (uint8_t)rng_range(0, 11);
    c->health = 1000;
    c->driver = driver;
    c->gx = (int16_t)((int)x / TILE);
    c->gy = (int16_t)((int)y / TILE);
    c->half_len = model_half_len(model, false);
    return i;
}

static uint8_t random_model(void) {
    uint32_t total = 0;
    for(int i = 0; i < GTF_CAR_MODEL_COUNT; i++) {
        if(gtf_car_models[i].kind != GTF_KIND_BOAT) total += gtf_car_models[i].weight;
    }
    uint32_t r = rng() % total;
    for(int i = 0; i < GTF_CAR_MODEL_COUNT; i++) {
        if(gtf_car_models[i].kind == GTF_KIND_BOAT) continue;
        if(r < gtf_car_models[i].weight) return (uint8_t)i;
        r -= gtf_car_models[i].weight;
    }
    return 0;
}

static bool is_lane(uint8_t t) {
    return t == T_ROAD || t == T_STREET;
}

// A point in a ring around the camera, off screen.
static float ring_min = SPAWN_MIN;

// A point in a ring around the camera that the camera isn't looking at, so nothing pops in.
static void ring_point(float* x, float* y) {
    float yaw = render3d_yaw();
    for(int tries = 0; tries < 6; tries++) {
        float a = rngf() * 2 * PI, r = ring_min + rngf() * (SPAWN_MAX - ring_min);
        *x = G.cam_x + m_cos(a) * r;
        *y = G.cam_y + m_sin(a) * r;
        if(ring_min < SPAWN_MIN || m_abs(m_wrap_angle(a - yaw)) > 0.9f) return;
    }
}

static void spawn_traffic(bool police) {
    float x, y;
    ring_point(&x, &y);
    int tx = (int)x / TILE, ty = (int)y / TILE;
    if(!is_lane(map_tile(tx, ty))) return;
    int dirs[4], n = 0;
    for(int d = 0; d < 4; d++) {
        if(is_lane(map_tile(tx + DX[d], ty + DY[d]))) dirs[n++] = d;
    }
    if(!n) return;
    int d = dirs[rng() % n];
    // Main roads get the odd BVG bus; saloons are sometimes taxis.
    bool bus = !police && map_tile(tx, ty) == T_ROAD && rng() % 8 == 0;
    uint8_t model = police ? GTF_MODEL_TEMPELHOF_RS : bus ? GTF_MODEL_LIEFERBLITZ : random_model();
    int i = car_spawn(model, tx * TILE + TILE / 2.0f, ty * TILE + TILE / 2.0f, m_atan2(DY[d], DX[d]), police ? DRIVER_COP : DRIVER_AI);
    if(i < 0) return;
    G.cars[i].bus = bus;
    if(bus) G.cars[i].half_len = model_half_len(model, true);
    G.cars[i].taxi = !bus && !police && (model == GTF_MODEL_PENDLER || model == GTF_MODEL_FAMILIA || model == GTF_MODEL_KOMBI_90 ||
                                         model == GTF_MODEL_DIREKTOR) && rng() % 3 == 0;
    G.cars[i].dir = (uint8_t)d;
    G.cars[i].police = police;
    if(police) {
        G.cars[i].vx = DX[d] * 40.0f;
        G.cars[i].vy = DY[d] * 40.0f;
    }
}

static int free_ped_slot(void) {
    for(int i = 0; i < MAX_PEDS; i++) {
        if(!G.peds[i].active) return i;
    }
    return -1;
}

int ped_spawn(uint8_t kind, float x, float y) {
    int i = free_ped_slot();
    if(i < 0) return -1;
    Ped* p = &G.peds[i];
    mem_set(p, 0, sizeof(*p));
    p->active = true;
    p->kind = kind;
    p->x = x;
    p->y = y;
    p->a = rngf() * 2 * PI;
    p->health = kind == PED_COP ? 100 : 60;
    p->look = (uint8_t)rng_range(0, 255);
    p->timer = 1 + rngf() * 3;
    p->state = kind == PED_COP ? PS_CHASE : PS_WALK;
    return i;
}

static int spawn_crowd(void) {
    float x, y;
    ring_point(&x, &y);
    uint8_t t = map_at(x, y);
    if(t != T_FOOT && t != T_PARK && t != T_LOT) return 0;
    return ped_spawn(PED_CIVIL, x, y) >= 0;
}

static void manage_population(void) {
    int traffic = 0, crowd = 0, cops = 0;
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(!c->active || i == G.p.car) continue;
        float d = dist2(c->x, c->y, G.cam_x, G.cam_y);
        if(d > DESPAWN * DESPAWN && !c->mission) {
            c->active = false;
            continue;
        }
        if(c->driver == DRIVER_AI) traffic++;
        if(c->driver == DRIVER_COP) cops++;
    }
    for(int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &G.peds[i];
        if(!p->active) continue;
        if(dist2(p->x, p->y, G.cam_x, G.cam_y) > DESPAWN * DESPAWN && p->kind != PED_TARGET) {
            p->active = false;
            continue;
        }
        if(p->kind == PED_CIVIL) crowd++;
        if(p->kind == PED_COP && p->health > 0) cops++;
    }
    for(int k = 0; k < 10 && traffic < TRAFFIC; k++) {
        int before = 0;
        for(int j = 0; j < MAX_CARS; j++) before += G.cars[j].active;
        spawn_traffic(false);
        int after = 0;
        for(int j = 0; j < MAX_CARS; j++) after += G.cars[j].active;
        if(after > before) traffic++;
    }
    for(int k = 0; k < 10 && crowd < CROWD; k++) crowd += spawn_crowd();
    int want = G.p.wanted == 0 ? 0 : G.p.wanted == 1 ? 1 : G.p.wanted * 2 - 1;
    if(cops < want) spawn_traffic(true);
}

// --- Damage and explosions -------------------------------------------------------------------------

static void panic(float x, float y, float radius) {
    for(int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &G.peds[i];
        if(!p->active || p->kind != PED_CIVIL || p->health <= 0) continue;
        if(dist2(p->x, p->y, x, y) > radius * radius) continue;
        p->state = PS_FLEE;
        p->timer = 4 + rngf() * 3;
        p->a = m_atan2(p->y - y, p->x - x);
    }
    // Drivers nearby put their foot down and stop caring about red lights for a while.
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(c->active && c->driver == DRIVER_AI && dist2(c->x, c->y, x, y) < radius * radius * 1.5f) c->think = 6;
    }
}

static void kill_ped(Ped* p, bool by_player) {
    if(p->health <= 0) return;
    p->health = 0;
    p->timer = 25;
    particle(P_BLOOD, p->x, p->y, 0, 0, 25);
    panic(p->x, p->y, 110);
    if(!by_player) return;
    G.peds_killed++;
    if(p->kind == PED_COP) {
        G.cops_killed++;
        add_wanted(G.p.wanted < 2 ? 2 - G.p.wanted + 1 : 1);
    } else {
        G.p.money += rng_range(10, 40);
        add_wanted(1);
    }
    story_ped_killed(p);
}

static void hurt_player(int amount) {
    if(G.p.health <= 0) return;
    int absorbed = G.p.armor < amount ? G.p.armor : amount;
    G.p.armor -= absorbed;
    G.p.health -= amount - absorbed;
    G.p.hurt = 0.25f;
    G.shake = 0.15f;
    sfx_hit();
    if(G.p.health <= 0) G.p.health = 0;
}

void car_damage(int i, int amount) {
    Car* c = &G.cars[i];
    if(!c->active || c->health <= 0) return;
    c->health -= (int16_t)amount;
    if(c->health <= 0) {
        c->health = 0;
        c->fire = 3.0f;
        if(i == G.p.car) show_msg("It's on fire! Get out!");
    }
}

void explode(float x, float y) {
    particle(P_FLASH, x, y, 0, 0, 0.35f);
    particle(P_SCORCH, x, y, 0, 0, 30);
    for(int k = 0; k < 14; k++) {
        float a = rngf() * 2 * PI, s = 20 + rngf() * 60;
        particle(k < 8 ? P_FIRE : P_SMOKE, x, y, m_cos(a) * s, m_sin(a) * s, 0.6f + rngf() * 0.8f);
    }
    G.shake = 0.45f;
    sfx_explosion();
    panic(x, y, 200);
    for(int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &G.peds[i];
        if(p->active && p->health > 0 && dist2(p->x, p->y, x, y) < 40 * 40) kill_ped(p, true);
    }
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(c->active && c->health > 0 && dist2(c->x, c->y, x, y) < 40 * 40) car_damage(i, 700);
    }
    if(dist2(G.p.x, G.p.y, x, y) < 40 * 40) hurt_player(G.p.car >= 0 ? 35 : 70);
    if(G.heli.active && dist2(G.heli.x, G.heli.y, x, y) < 30 * 30) {
        G.heli.active = false;
        story_car_destroyed(-2);
    }
}

static void blow_up_car(int i) {
    Car* c = &G.cars[i];
    explode(c->x, c->y);
    c->fire = 0;
    c->health = 0;
    c->driver = DRIVER_NONE;
    c->vx = c->vy = c->spin = 0;
    if(i == G.p.car) {
        G.p.car = -1;
        hurt_player(200);
    }
    if(c->police) add_wanted(1);
    story_car_destroyed(i);
}

static bool car_near(const Car* c, float x, float y, float r);

// --- Bullets ------------------------------------------------------------------------------------------------

static void fire(float x, float y, float a, uint8_t weapon, bool from_player) {
    const WeaponDef* w = &WEAPONS[weapon];
    for(int k = 0; k < w->pellets; k++) {
        int slot = -1;
        for(int i = 0; i < MAX_BULLETS; i++) {
            if(!G.bullets[i].active) {
                slot = i;
                break;
            }
        }
        if(slot < 0) return;
        float aa = a + (rngf() - 0.5f) * 2 * w->spread;
        Bullet* b = &G.bullets[slot];
        b->active = true;
        b->x = x + m_cos(a) * 6;
        b->y = y + m_sin(a) * 6;
        b->vx = m_cos(aa) * w->speed;
        b->vy = m_sin(aa) * w->speed;
        b->life = weapon == W_ROCKET ? 2.0f : 0.7f;
        b->weapon = weapon;
        b->from_player = from_player;
    }
    particle(P_FLASH, x + m_cos(a) * 7, y + m_sin(a) * 7, 0, 0, 0.06f);
    sfx_shot(weapon);
    panic(x, y, from_player ? 150 : 90);
}

static void update_bullets(float dt) {
    for(int i = 0; i < MAX_BULLETS; i++) {
        Bullet* b = &G.bullets[i];
        if(!b->active) continue;
        b->life -= dt;
        // Move in small steps so fast bullets can't skip through things.
        int steps = 3;
        bool hit = false;
        for(int s = 0; s < steps && !hit; s++) {
            b->x += b->vx * dt / steps;
            b->y += b->vy * dt / steps;
            if(b->weapon == W_ROCKET && (s & 1)) particle(P_SMOKE, b->x, b->y, 0, 0, 0.5f);
            if(map_at(b->x, b->y) == T_BUILDING) {
                hit = true;
                for(int k = 0; k < 3; k++) particle(P_SPARK, b->x, b->y, (rngf() - 0.5f) * 80, (rngf() - 0.5f) * 80, 0.2f);
                break;
            }
            float dmg = WEAPONS[b->weapon].damage;
            if(b->from_player) {
                for(int k = 0; k < MAX_PEDS && !hit; k++) {
                    Ped* p = &G.peds[k];
                    if(!p->active || p->health <= 0 || dist2(p->x, p->y, b->x, b->y) > 4.5f * 4.5f) continue;
                    hit = true;
                    if(b->weapon != W_ROCKET) {
                        p->health -= (int16_t)dmg;
                        particle(P_BLOOD, p->x, p->y, 0, 0, 10);
                        if(p->health <= 0) kill_ped(p, true);
                        else if(p->kind == PED_CIVIL) panic(p->x, p->y, 40);
                        else add_wanted(G.p.wanted < 2 ? 1 : 0);
                    }
                }
                if(!hit && G.heli.active && dist2(G.heli.x, G.heli.y, b->x, b->y) < 11 * 11) {
                    hit = true;
                    G.heli.shoot += 0.1f;
                    particle(P_SPARK, b->x, b->y, 0, 0, 0.2f);
                    if(b->weapon != W_ROCKET && rng() % 18 == 0) explode(G.heli.x, G.heli.y);
                }
            } else if(G.p.health > 0 && dist2(G.p.x, G.p.y, b->x, b->y) < 5 * 5) {
                hit = true;
                hurt_player(G.p.car >= 0 ? 2 : (int)(dmg * 0.3f));
            }
            for(int k = 0; k < MAX_CARS && !hit; k++) {
                Car* c = &G.cars[k];
                if(!c->active || !car_near(c, b->x, b->y, CAR_RADIUS)) continue;
                if(b->from_player && k == G.p.car) continue;
                if(!b->from_player && c->tank && b->life > 1.8f) continue;
                hit = true;
                if(b->weapon != W_ROCKET) {
                    car_damage(k, (int)(dmg * 3));
                    particle(P_SPARK, b->x, b->y, 0, 0, 0.15f);
                    if(b->from_player && c->police) add_wanted(G.p.wanted < 1 ? 1 : 0);
                }
            }
        }
        if(hit || b->life <= 0) {
            if(b->weapon == W_ROCKET) explode(b->x, b->y);
            b->active = false;
        }
    }
}

// --- Cars ---------------------------------------------------------------------------------------------------

static bool car_blocked(const Car* c, float x, float y, float a) {
    bool boat = car_is_boat(c);
    float ca = m_cos(a), sa = m_sin(a);
    float hl = c->half_len > 1 ? c->half_len - 1 : 6, hw = c->bus ? 3.8f : 3;
    // The four corners, and the middle of each long side for long vehicles.
    float pts[6][2] = {{hl, hw}, {hl, -hw}, {-hl, hw}, {-hl, -hw}, {0, hw}, {0, -hw}};
    int n = hl > 9 ? 6 : 4;
    for(int k = 0; k < n; k++) {
        float px = x + ca * pts[k][0] - sa * pts[k][1], py = y + sa * pts[k][0] + ca * pts[k][1];
        if(car_solid_tile(map_at(px, py), boat)) return true;
    }
    return false;
}

// Vehicles as circles for bumping and hitting: one for a car, a row of them for a bus.
static int car_circles(const Car* c, float* cx, float* cy) {
    if(!c->bus) {
        cx[0] = c->x;
        cy[0] = c->y;
        return 1;
    }
    for(int k = 0; k < 3; k++) {
        cx[k] = c->x + m_cos(c->a) * (k - 1) * 12;
        cy[k] = c->y + m_sin(c->a) * (k - 1) * 12;
    }
    return 3;
}

// Is a point within r of a vehicle's body?
static bool car_near(const Car* c, float x, float y, float r) {
    float cx[3], cy[3];
    int n = car_circles(c, cx, cy);
    for(int k = 0; k < n; k++) {
        if(dist2(cx[k], cy[k], x, y) < r * r) return true;
    }
    return false;
}

static float car_top(const Car* c) {
    float top = gtf_car_models[c->model].top_speed * 18.0f; // half the speed it used to be
    if(c->police) top *= 1.1f;
    if(c->tank) top = 35;
    if(c->bus) top *= 0.75f;
    if(c->health < 300) top *= 0.7f;
    return top;
}

// Throttle -1..1, steer -1..1: arcade physics with grip and drifting.
static void drive(int i, float throttle, float steer, bool handbrake, float dt) {
    Car* c = &G.cars[i];
    float ca = m_cos(c->a), sa = m_sin(c->a);
    float fwd = c->vx * ca + c->vy * sa, side = -c->vx * sa + c->vy * ca;
    float top = car_top(c), accel = gtf_car_models[c->model].accel * 450.0f;
    if(c->health <= 0) throttle = 0;
    if(throttle > 0) {
        fwd += accel * throttle * dt * (fwd < 0 ? 2.5f : 1.0f);
    } else if(throttle < 0) {
        fwd += accel * throttle * dt * (fwd > 0 ? 2.5f : 0.6f);
    } else {
        fwd -= fwd * 1.2f * dt;
    }
    if(fwd > top) fwd = top;
    if(fwd < -top * 0.4f) fwd = -top * 0.4f;
    float grip = handbrake ? 1.5f : 9.0f;
    side -= side * grip * dt;
    if(handbrake) fwd -= fwd * 0.9f * dt;
    if(handbrake && m_abs(side) > 20 && i == G.p.car) {
        // Skid marks under the back wheels.
        particle(P_SKID, c->x - ca * 5 - sa * 3, c->y - sa * 5 + ca * 3, 0, 0, 6);
        particle(P_SKID, c->x - ca * 5 + sa * 3, c->y - sa * 5 - ca * 3, 0, 0, 6);
    }
    float speed_f = m_clamp(m_abs(fwd) / 30.0f, 0, 1);
    float turn = steer * 2.8f * speed_f * (fwd < 0 ? -1 : 1) * (handbrake ? 1.5f : 1.0f);
    c->a = m_wrap_angle(c->a + turn * dt);
    ca = m_cos(c->a);
    sa = m_sin(c->a);
    c->vx = ca * fwd - sa * side;
    c->vy = sa * fwd + ca * side;

    float nx = c->x + c->vx * dt, ny = c->y + c->vy * dt;
    if(!car_blocked(c, nx, ny, c->a)) {
        c->x = nx;
        c->y = ny;
    } else if(!car_blocked(c, nx, c->y, c->a)) {
        c->x = nx;
        c->vy *= -0.2f;
    } else if(!car_blocked(c, c->x, ny, c->a)) {
        c->y = ny;
        c->vx *= -0.2f;
    } else {
        float speed = m_sqrt(c->vx * c->vx + c->vy * c->vy);
        if(speed > 25) {
            car_damage(i, (int)(speed * 1.6f));
            for(int k = 0; k < 4; k++) particle(P_SPARK, c->x + ca * 7, c->y + sa * 7, (rngf() - 0.5f) * 90, (rngf() - 0.5f) * 90, 0.25f);
            if(i == G.p.car) {
                G.shake = 0.2f;
                sfx_crash(speed / 150);
            }
        }
        c->vx *= -0.3f;
        c->vy *= -0.3f;
        if(car_blocked(c, c->x, c->y, c->a)) c->a = m_wrap_angle(c->a - turn * dt * 2);
    }
}

// --- Traffic ------------------------------------------------------------------------------------------------
// Drivers follow the lanes from tile to tile on the right-hand side, choose turns at junctions,
// keep a gap to whatever is ahead, stop at red lights, pull over for police with sirens on, pass
// a stopped car on the other side, and floor it when there's shooting.

#define LANE_OFFSET 11.0f // right of the tile's centre line
#define STOP_GAP 14.0f

static float forward_speed(const Car* c) {
    return c->vx * m_cos(c->a) + c->vy * m_sin(c->a);
}

// The nearest thing in our path within `look` units: cars, people, the player.
static float obstacle_ahead(int i, float look, bool* stopped_car) {
    const Car* c = &G.cars[i];
    float ca = m_cos(c->a), sa = m_sin(c->a), best = look;
    *stopped_car = false;
    for(int k = 0; k < MAX_CARS; k++) {
        const Car* o = &G.cars[k];
        if(k == i || !o->active) continue;
        // Where it is now, and where it'll be in a moment (a car crossing in front of us).
        for(int when = 0; when < 2; when++) {
            float rx = o->x + o->vx * 0.6f * when - c->x, ry = o->y + o->vy * 0.6f * when - c->y;
            float along = rx * ca + ry * sa, side = -rx * sa + ry * ca;
            if(along <= 0 || along >= best || m_abs(side) > 7.5f) continue;
            best = along;
            *stopped_car = when == 0 && m_abs(o->vx) + m_abs(o->vy) < 3;
        }
    }
    for(int k = 0; k < MAX_PEDS; k++) {
        const Ped* p = &G.peds[k];
        if(!p->active || p->health <= 0) continue;
        float rx = p->x - c->x, ry = p->y - c->y;
        float along = rx * ca + ry * sa, side = -rx * sa + ry * ca;
        if(along > 0 && along < best && m_abs(side) < 6.5f) {
            best = along;
            *stopped_car = false;
        }
    }
    if(G.p.car < 0 || G.p.car != i) {
        float rx = G.p.x - c->x, ry = G.p.y - c->y;
        float along = rx * ca + ry * sa, side = -rx * sa + ry * ca;
        if(along > 0 && along < best && m_abs(side) < 7.5f) best = along;
    }
    return best;
}

static bool siren_near(const Car* c) {
    if(G.p.wanted == 0) return false;
    for(int k = 0; k < MAX_CARS; k++) {
        const Car* o = &G.cars[k];
        if(o != c && o->active && o->driver == DRIVER_COP && dist2(o->x, o->y, c->x, c->y) < 130 * 130) return true;
    }
    return false;
}

static void ai_drive(int i, float dt) {
    Car* c = &G.cars[i];
    int d = c->dir;
    float ca = m_cos(c->a), sa = m_sin(c->a);
    float speed = forward_speed(c);
    bool frightened = c->think > 0, pull_over = !frightened && siren_near(c);
    if(c->think > 0) c->think -= dt;
    if(c->overtake > 0) c->overtake -= dt;
    // Aim for the right-hand lane of the tile ahead (or the left one while overtaking).
    float side = c->overtake > 0 ? -LANE_OFFSET : LANE_OFFSET + (pull_over ? 6 : 0);
    float tx = c->gx * TILE + TILE / 2.0f + -DY[d] * -side, ty = c->gy * TILE + TILE / 2.0f + DX[d] * side;
    if(dist2(c->x, c->y, tx, ty) < 14 * 14) {
        int ngx = c->gx + DX[d], ngy = c->gy + DY[d];
        if(is_lane(map_tile(ngx, ngy))) {
            c->gx = (int16_t)ngx;
            c->gy = (int16_t)ngy;
            // At a junction, maybe turn; otherwise follow the road.
            int opts[4], n = 0;
            bool straight = false;
            for(int k = 0; k < 4; k++) {
                if(k == (d + 2) % 4 || !is_lane(map_tile(ngx + DX[k], ngy + DY[k]))) continue;
                opts[n++] = k;
                straight |= k == d;
            }
            if(n && !(straight && (!junction(ngx, ngy) || rng() % 100 < 65))) c->dir = (uint8_t)opts[rng() % n];
            else if(!n) c->dir = (uint8_t)((d + 2) % 4);
        } else {
            c->dir = (uint8_t)((d + 2) % 4);
        }
        return;
    }
    float want = m_atan2(ty - c->y, tx - c->x);
    float diff = m_wrap_angle(want - c->a);
    float steer = m_clamp(diff * 2.5f, -1, 1);
    // How fast to go: cruise, slower on side streets and through bends.
    float top = car_top(c);
    float target = (map_tile(c->gx, c->gy) == T_ROAD ? 0.55f : 0.42f) * top;
    if(m_abs(diff) > 0.5f) target = 0.22f * top;
    if(frightened) target = 0.85f * top;
    if(pull_over) target = 0;
    // Keep a gap to whatever's ahead.
    bool stopped_car;
    float look = 16 + m_abs(speed) * 1.4f;
    float gap = obstacle_ahead(i, look, &stopped_car);
    if(gap < look) {
        float t2 = (gap - STOP_GAP) * 1.2f;
        if(t2 < target) target = t2 < 0 ? 0 : t2;
    }
    // The junction ahead: stop at its edge on red; where there are no lights, slow down and give
    // way to anything already crossing.
    if(!frightened && junction(c->gx, c->gy) && !junction((int)(c->x / TILE), (int)(c->y / TILE))) {
        float edge = (DX[d] ? (c->gx + (DX[d] < 0)) * TILE - c->x : (c->gy + (DY[d] < 0)) * TILE - c->y) * (DX[d] + DY[d]);
        bool stop = false;
        if(junction_lights(c->gx, c->gy)) {
            int light = light_state(c->gx, c->gy, d);
            stop = light == LIGHT_RED || (light == LIGHT_AMBER && edge > speed * 0.8f);
        } else {
            float slow = 0.25f * top + edge * 0.4f;
            if(slow < target) target = slow;
            float jx = c->gx * TILE + TILE / 2.0f, jy = c->gy * TILE + TILE / 2.0f;
            for(int k = 0; k < MAX_CARS && !stop; k++) {
                const Car* o = &G.cars[k];
                if(k == i || !o->active || m_abs(o->vx) + m_abs(o->vy) < 4) continue;
                if(dist2(o->x, o->y, jx, jy) > 34 * 34) continue;
                // Someone crossing our way (not just ahead of us going the same way).
                float oa = m_atan2(o->vy, o->vx);
                if(m_abs(m_wrap_angle(oa - c->a)) > 0.6f) stop = true;
            }
        }
        if(stop) {
            float t2 = (edge - 6) * 1.1f;
            if(t2 < target) target = t2 < 0 ? 0 : t2;
        }
    }
    // A zebra crossing ahead with someone on it or waiting by it: stop.
    for(int ahead = 0; ahead < 2 && !frightened; ahead++) {
        int zx = c->gx + DX[d] * ahead, zy = c->gy + DY[d] * ahead;
        if(PROP_FEATURE(tile_props(zx, zy)) != FEAT_ZEBRA) continue;
        float zcx = zx * TILE + TILE / 2.0f, zcy = zy * TILE + TILE / 2.0f;
        for(int k = 0; k < MAX_PEDS; k++) {
            const Ped* p = &G.peds[k];
            if(!p->active || p->health <= 0 || dist2(p->x, p->y, zcx, zcy) > 30 * 30) continue;
            float to = m_sqrt(dist2(c->x, c->y, zcx, zcy)) - TILE / 2.0f - 6;
            float t2 = to * 1.1f;
            if(t2 < target) target = t2 < 0 ? 0 : t2;
            break;
        }
    }
    float throttle = m_clamp((target - speed) * 0.12f, -1, 1);
    if(target < 1 && speed < 2) throttle = 0;
    // Stuck behind a stopped car: pass it. Stuck for a long time: turn round.
    if(m_abs(speed) < 2 && !pull_over) {
        c->stuck += dt;
        if(stopped_car && c->stuck > 3 && c->overtake <= 0) {
            c->overtake = 4;
        } else if(c->stuck > 9) {
            c->dir = (uint8_t)((c->dir + 2) % 4);
            c->gx = (int16_t)((int)c->x / TILE);
            c->gy = (int16_t)((int)c->y / TILE);
            c->stuck = 0;
            c->overtake = 0;
        }
    } else {
        c->stuck = 0;
    }
    (void)ca;
    (void)sa;
    drive(i, throttle, steer, false, dt);
}

// --- The police's route map -------------------------------------------------------------------------------
// Every so often, a breadth-first search out from the player over the streets nearby: each
// tile gets its distance to you, and police cars and officers follow it downhill.

#define FIELD 200
static uint16_t field[FIELD][FIELD];
static int field_x0, field_y0;
static float field_age = 99;
static int16_t queue_x[FIELD * FIELD], queue_y[FIELD * FIELD];

static void update_field(float dt) {
    field_age += dt;
    if(G.p.wanted == 0 || field_age < 0.5f) return;
    field_age = 0;
    int px = (int)(G.p.x / TILE), py = (int)(G.p.y / TILE);
    field_x0 = px - FIELD / 2;
    field_y0 = py - FIELD / 2;
    mem_set(field, 0xFF, sizeof(field));
    int head = 0, tail = 0;
    field[FIELD / 2][FIELD / 2] = 0;
    queue_x[tail] = FIELD / 2;
    queue_y[tail++] = FIELD / 2;
    while(head < tail) {
        int x = queue_x[head], y = queue_y[head++];
        uint16_t dnext = (uint16_t)(field[y][x] + 1);
        for(int k = 0; k < 4; k++) {
            int nx = x + DX[k], ny = y + DY[k];
            if(nx < 0 || ny < 0 || nx >= FIELD || ny >= FIELD || field[ny][nx] != 0xFFFF) continue;
            if(!tile_drivable(map_tile(field_x0 + nx, field_y0 + ny))) continue;
            field[ny][nx] = dnext;
            queue_x[tail] = (int16_t)nx;
            queue_y[tail++] = (int16_t)ny;
        }
    }
}

// The point a few steps downhill from (x, y) towards the player; false if off the map.
static bool field_target(float x, float y, int steps, float* ox, float* oy) {
    int fx = (int)(x / TILE) - field_x0, fy = (int)(y / TILE) - field_y0;
    if(fx < 0 || fy < 0 || fx >= FIELD || fy >= FIELD || field[fy][fx] == 0xFFFF) return false;
    for(int s = 0; s < steps; s++) {
        int best = -1;
        uint16_t bd = field[fy][fx];
        for(int k = 0; k < 4; k++) {
            int nx = fx + DX[k], ny = fy + DY[k];
            if(nx < 0 || ny < 0 || nx >= FIELD || ny >= FIELD) continue;
            if(field[ny][nx] < bd) {
                bd = field[ny][nx];
                best = k;
            }
        }
        if(best < 0) break;
        fx += DX[best];
        fy += DY[best];
    }
    *ox = (field_x0 + fx) * TILE + TILE / 2.0f;
    *oy = (field_y0 + fy) * TILE + TILE / 2.0f;
    return true;
}

// Is there a clear line between two points (no buildings)?
static bool clear_line(float ax, float ay, float bx, float by) {
    float d = m_sqrt(dist2(ax, ay, bx, by));
    int n = (int)(d / (TILE / 3)) + 1;
    for(int k = 1; k < n; k++) {
        float t = (float)k / n;
        if(map_at(ax + (bx - ax) * t, ay + (by - ay) * t) == T_BUILDING) return false;
    }
    return true;
}

// Police drive straight at you, and get out when you're on foot.
static void tank_drive(int i, float dt) {
    Car* c = &G.cars[i];
    float d = m_sqrt(dist2(c->x, c->y, G.p.x, G.p.y));
    float want = m_atan2(G.p.y - c->y, G.p.x - c->x);
    float diff = m_wrap_angle(want - c->a);
    c->think -= dt;
    if(c->think <= 0 && d < 200) {
        fire(c->x, c->y, want, W_ROCKET, false);
        c->think = 2.6f + rngf();
    }
    if(c->stuck > 1.2f) {
        drive(i, -0.6f, diff > 0 ? -1 : 1, false, dt);
        c->stuck -= dt * 2;
        return;
    }
    float bx = c->x, by = c->y;
    drive(i, d < 60 ? 0 : 0.6f, m_clamp(diff * 3, -1, 1), false, dt);
    if(d >= 60 && dist2(bx, by, c->x, c->y) < 0.05f * dt * 60) c->stuck += dt;
    else if(c->stuck > 0) c->stuck -= dt;
}

static void cop_drive(int i, float dt) {
    Car* c = &G.cars[i];
    if(c->tank) {
        tank_drive(i, dt);
        return;
    }
    if(G.p.wanted == 0) {
        c->driver = DRIVER_AI;
        c->gx = (int16_t)((int)c->x / TILE);
        c->gy = (int16_t)((int)c->y / TILE);
        return;
    }
    float d = m_sqrt(dist2(c->x, c->y, G.p.x, G.p.y));
    if(G.p.car < 0 && d < 70 && clear_line(c->x, c->y, G.p.x, G.p.y)) {
        // Out of the car and after you on foot.
        drive(i, -1, 0, true, dt);
        if(m_abs(c->vx) + m_abs(c->vy) < 20) {
            ped_spawn(PED_COP, c->x + m_cos(c->a + PI / 2) * 9, c->y + m_sin(c->a + PI / 2) * 9);
            c->driver = DRIVER_NONE;
            c->parked = true;
        }
        return;
    }
    float aim_x = G.p.x, aim_y = G.p.y;
    if(G.p.car >= 0) {
        aim_x += G.cars[G.p.car].vx * 0.4f;
        aim_y += G.cars[G.p.car].vy * 0.4f;
    }
    // Out of sight round a corner: follow the streets instead of ploughing into the buildings.
    if(d > 60 && !clear_line(c->x, c->y, G.p.x, G.p.y)) field_target(c->x, c->y, 3, &aim_x, &aim_y);
    float want = m_atan2(aim_y - c->y, aim_x - c->x);
    float diff = m_wrap_angle(want - c->a);
    float throttle = d < 30 ? 0.4f : 1.0f;
    c->think -= dt;
    if(c->stuck > 1.2f) {
        // Reverse out of whatever it ran into.
        drive(i, -1, diff > 0 ? -1 : 1, false, dt);
        c->stuck -= dt * 2;
        return;
    }
    float before_x = c->x, before_y = c->y;
    drive(i, m_abs(diff) > 1.6f ? -0.5f : throttle, m_clamp(diff * 3, -1, 1), m_abs(diff) > 1.2f, dt);
    if(dist2(before_x, before_y, c->x, c->y) < 0.1f * dt * 60) c->stuck += dt;
    else if(c->stuck > 0) c->stuck -= dt;
}

static void update_cars(float dt) {
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(!c->active) continue;
        if(c->fire > 0) {
            c->fire -= dt;
            if(rng() % 3 == 0) particle(P_FIRE, c->x + (rngf() - 0.5f) * 8, c->y + (rngf() - 0.5f) * 6, 0, -10, 0.5f);
            if(c->fire <= 0) blow_up_car(i);
        } else if(c->health > 0 && c->health < 350 && rng() % 5 == 0) {
            particle(P_SMOKE, c->x, c->y, 0, -8, 1.2f);
        }
        if(i == G.p.car) continue;
        switch(c->driver) {
        case DRIVER_AI:
            ai_drive(i, dt);
            break;
        case DRIVER_COP:
            cop_drive(i, dt);
            break;
        default:
            drive(i, 0, 0, true, dt); // rolls to a stop
            break;
        }
    }
    // Cars bumping into each other.
    for(int i = 0; i < MAX_CARS; i++) {
        Car* a = &G.cars[i];
        if(!a->active) continue;
        for(int j = i + 1; j < MAX_CARS; j++) {
            Car* b = &G.cars[j];
            if(!b->active) continue;
            // The closest pair of body circles.
            float ax[3], ay[3], bx[3], by[3], dx = 0, dy = 0, d2 = 1e18f;
            int na = car_circles(a, ax, ay), nb = car_circles(b, bx, by);
            for(int p = 0; p < na; p++) {
                for(int q = 0; q < nb; q++) {
                    float ex = bx[q] - ax[p], ey = by[q] - ay[p], e2 = ex * ex + ey * ey;
                    if(e2 < d2) {
                        d2 = e2;
                        dx = ex;
                        dy = ey;
                    }
                }
            }
            if(d2 > (CAR_RADIUS * 2) * (CAR_RADIUS * 2) || d2 < 0.01f) continue;
            float d = m_sqrt(d2), push = (CAR_RADIUS * 2 - d) / 2;
            dx /= d;
            dy /= d;
            if(!car_blocked(a, a->x - dx * push, a->y - dy * push, a->a)) {
                a->x -= dx * push;
                a->y -= dy * push;
            }
            if(!car_blocked(b, b->x + dx * push, b->y + dy * push, b->a)) {
                b->x += dx * push;
                b->y += dy * push;
            }
            float rel = (a->vx - b->vx) * dx + (a->vy - b->vy) * dy;
            if(rel > 0) {
                a->vx -= dx * rel * 0.6f;
                a->vy -= dy * rel * 0.6f;
                b->vx += dx * rel * 0.6f;
                b->vy += dy * rel * 0.6f;
                if(rel > 20) {
                    car_damage(i, (int)(rel * 2.4f));
                    car_damage(j, (int)(rel * 2.4f));
                    particle(P_SPARK, a->x + dx * 7, a->y + dy * 7, 0, 0, 0.2f);
                    if(i == G.p.car || j == G.p.car) {
                        sfx_crash(rel / 120);
                        G.shake = 0.15f;
                        if(a->police || b->police) add_wanted(G.p.wanted < 1 ? 1 : 0);
                    }
                }
            }
        }
    }
}

// --- People ---------------------------------------------------------------------------------------------------

static bool ped_walkable(float x, float y, bool fleeing) {
    uint8_t t = map_at(x, y);
    if(fleeing) return tile_walkable(t);
    return t == T_FOOT || t == T_PARK || t == T_LOT || t == T_SAND || is_lane(t);
}

static bool calm_tile(uint8_t t) {
    return t == T_FOOT || t == T_PARK || t == T_LOT || t == T_SAND;
}

// Can someone walking in direction d step onto this tile? Pavements and squares, yes. A road
// only at a crossing beside a junction, across the traffic, while their way has green.
// Returns 0 no, 1 yes, 2 not yet (wait for the lights).
static int may_enter(int tx, int ty, int d, bool on_road) {
    uint8_t t = map_tile(tx, ty);
    if(calm_tile(t)) return 1;
    if(!is_lane(t)) return 0;
    if(on_road) return 1; // already crossing: keep going
    for(int k = 0; k < 4; k++) {
        if((k & 1) == (d & 1)) continue; // the junction must be beside us, not ahead
        int jx = tx + DX[k], jy = ty + DY[k];
        if(!junction(jx, jy)) continue;
        if(junction_lights(jx, jy)) return light_state(jx, jy, d) == LIGHT_GREEN ? 1 : 2;
        // No lights: look both ways and go when nothing's coming.
        float cx = tx * TILE + TILE / 2.0f, cy = ty * TILE + TILE / 2.0f;
        for(int i = 0; i < MAX_CARS; i++) {
            const Car* c = &G.cars[i];
            if(c->active && m_abs(c->vx) + m_abs(c->vy) > 4 && dist2(c->x, c->y, cx, cy) < 70 * 70) return 2;
        }
        return 1;
    }
    // A zebra crossing: cars stop for you, so just go.
    if(PROP_FEATURE(tile_props(tx, ty)) == FEAT_ZEBRA) return 1;
    return 0;
}

// Walking: from tile to tile along the pavement, keeping to one side, stopping now and then.
static void ped_walk(Ped* p, float speed, float dt) {
    int tx = (int)(p->x / TILE), ty = (int)(p->y / TILE);
    if(p->gx == 0 && p->gy == 0) {
        p->gx = (int16_t)tx;
        p->gy = (int16_t)ty;
        p->dir = (uint8_t)(rng() % 4);
    }
    if(p->wait > 0) {
        p->wait -= dt;
        return;
    }
    float off = ((p->look % 21) - 10) * 1.1f;
    int d = p->dir;
    float gx = p->gx * TILE + TILE / 2.0f - DY[d] * off, gy = p->gy * TILE + TILE / 2.0f + DX[d] * off;
    if(dist2(p->x, p->y, gx, gy) < 5 * 5) {
        bool on_road = is_lane(map_tile(p->gx, p->gy));
        int opts[4], n = 0, straight = 0;
        for(int k = 0; k < 4; k++) {
            if(k == (d + 2) % 4) continue;
            // Halfway across a road: only straight on, to the other side.
            if(on_road && k != d) continue;
            int r = may_enter(p->gx + DX[k], p->gy + DY[k], k, on_road);
            if(r == 1) {
                opts[n++] = k;
                straight |= k == d;
            } else if(r == 2 && k == d && rng() % 100 < 70) {
                p->wait = 1.0f; // red: wait at the kerb
                return;
            }
        }
        if(straight && rng() % 100 < 80) {
            // carry on
        } else if(n) {
            p->dir = (uint8_t)opts[rng() % n];
        } else {
            p->dir = (uint8_t)((d + 2) % 4);
        }
        if(may_enter(p->gx + DX[p->dir], p->gy + DY[p->dir], p->dir, true) == 1 || !on_road) {
            p->gx = (int16_t)(p->gx + DX[p->dir]);
            p->gy = (int16_t)(p->gy + DY[p->dir]);
        }
        if(!on_road && rng() % 100 < 3) p->wait = 1.5f + rngf() * 3; // stop for a chat, a look in a window
        return;
    }
    float want = m_atan2(gy - p->y, gx - p->x);
    p->a = p->a + m_wrap_angle(want - p->a) * m_clamp(dt * 6, 0, 1);
    float nx = p->x + m_cos(p->a) * speed * dt, ny = p->y + m_sin(p->a) * speed * dt;
    if(ped_walkable(nx, ny, true)) {
        p->x = nx;
        p->y = ny;
    } else {
        // Somehow off course: start again from where we are.
        p->gx = (int16_t)tx;
        p->gy = (int16_t)ty;
        p->dir = (uint8_t)((p->dir + 1 + rng() % 3) % 4);
    }
    p->anim += dt * speed / 30;
}

// A car coming straight at you: jump out of the way.
static void ped_dodge(Ped* p) {
    if(p->dodge > 0) return;
    for(int k = 0; k < MAX_CARS; k++) {
        const Car* c = &G.cars[k];
        if(!c->active || dist2(c->x, c->y, p->x, p->y) > 50 * 50) continue;
        float speed = m_sqrt(c->vx * c->vx + c->vy * c->vy);
        if(speed < 8) continue;
        float hx = c->vx / speed, hy = c->vy / speed;
        float rx = p->x - c->x, ry = p->y - c->y;
        float along = rx * hx + ry * hy, side = -rx * hy + ry * hx;
        if(along <= 0 || m_abs(side) > 8) continue;
        p->dodge = 0.7f;
        p->a = m_atan2(hy, hx) + (side >= 0 ? PI / 2 : -PI / 2);
        return;
    }
}

static void update_peds(float dt) {
    for(int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &G.peds[i];
        if(!p->active) continue;
        if(p->health <= 0) {
            p->timer -= dt;
            if(p->timer <= 0) p->active = false;
            continue;
        }
        if(p->kind != PED_COP) ped_dodge(p);
        if(p->dodge > 0) {
            // Diving aside, fast.
            p->dodge -= dt;
            float nx = p->x + m_cos(p->a) * FLEE_SPEED * 1.4f * dt, ny = p->y + m_sin(p->a) * FLEE_SPEED * 1.4f * dt;
            if(ped_walkable(nx, ny, true)) {
                p->x = nx;
                p->y = ny;
            }
            p->anim += dt * 2;
            if(p->dodge <= 0) p->gx = p->gy = 0;
        } else if(p->kind == PED_COP) {
            // Cops come for you, round the corners if they have to; from two stars they shoot.
            float d = m_sqrt(dist2(p->x, p->y, G.p.x, G.p.y));
            float aim_x = G.p.x, aim_y = G.p.y;
            if(d > 40 && !clear_line(p->x, p->y, G.p.x, G.p.y)) field_target(p->x, p->y, 2, &aim_x, &aim_y);
            p->a = m_atan2(aim_y - p->y, aim_x - p->x);
            float speed = d > 10 ? 20 : 0;
            if(G.p.wanted == 0) {
                p->kind = PED_CIVIL;
                p->state = PS_WALK;
                p->gx = p->gy = 0;
            } else if(G.p.wanted >= 2 && d < 120 && clear_line(p->x, p->y, G.p.x, G.p.y)) {
                p->a = m_atan2(G.p.y - p->y, G.p.x - p->x);
                p->shoot -= dt;
                if(p->shoot <= 0) {
                    fire(p->x, p->y, p->a + (rngf() - 0.5f) * 0.35f, W_PISTOL, false);
                    p->shoot = 1.4f + rngf() * 1.0f;
                }
                if(d < 60) speed = 0;
            }
            if(d < 9 && G.p.car < 0 && G.p.wanted > 0) G.p.busted += dt * 2;
            float nx = p->x + m_cos(p->a) * speed * dt, ny = p->y + m_sin(p->a) * speed * dt;
            if(ped_walkable(nx, ny, true)) {
                p->x = nx;
                p->y = ny;
            } else if(ped_walkable(nx, p->y, true)) {
                p->x = nx;
            } else if(ped_walkable(p->x, ny, true)) {
                p->y = ny;
            }
            if(speed > 0) p->anim += dt * speed / 30;
        } else if(p->state == PS_FLEE) {
            // Running away: straight off, swerving round anything in the way.
            float speed = p->kind == PED_TARGET ? FLEE_SPEED * 0.8f : FLEE_SPEED;
            p->timer -= dt;
            if(p->timer <= 0) {
                p->state = PS_WALK;
                p->gx = p->gy = 0;
            }
            float nx = p->x + m_cos(p->a) * speed * dt, ny = p->y + m_sin(p->a) * speed * dt;
            if(ped_walkable(nx, ny, true)) {
                p->x = nx;
                p->y = ny;
            } else {
                p->a += (rng() & 1 ? 1 : -1) * (PI / 2 + rngf() * 0.6f);
            }
            p->anim += dt * speed / 30;
        } else {
            ped_walk(p, p->kind == PED_TARGET ? PED_SPEED * 0.7f : PED_SPEED * (0.85f + (p->look & 7) * 0.04f), dt);
        }
        // Run over by a car?
        for(int k = 0; k < MAX_CARS; k++) {
            Car* c = &G.cars[k];
            if(!c->active || !car_near(c, p->x, p->y, 8)) continue;
            float sp = m_sqrt(c->vx * c->vx + c->vy * c->vy);
            if(sp > 18) {
                kill_ped(p, k == G.p.car);
                break;
            }
        }
    }
}

// --- The helicopter -------------------------------------------------------------------------------------------

static void update_heli(float dt) {
    if(G.p.wanted >= 4 && !G.heli.active) {
        G.heli.active = true;
        G.heli.x = G.p.x - 300;
        G.heli.y = G.p.y - 200;
        G.heli.shoot = 3;
    }
    if(!G.heli.active) return;
    if(G.p.wanted < 3) {
        // Flies off.
        G.heli.x -= 120 * dt;
        G.heli.y -= 80 * dt;
        if(dist2(G.heli.x, G.heli.y, G.p.x, G.p.y) > 600 * 600) G.heli.active = false;
        return;
    }
    float dx = G.p.x - G.heli.x, dy = G.p.y - G.heli.y;
    float d = m_sqrt(dx * dx + dy * dy);
    G.heli.a = m_atan2(dy, dx);
    float speed = d > 50 ? 110 : 20;
    G.heli.x += dx / (d + 1) * speed * dt;
    G.heli.y += dy / (d + 1) * speed * dt;
    G.heli.shoot -= dt;
    if(G.heli.shoot <= 0 && d < 160) {
        fire(G.heli.x, G.heli.y, G.heli.a + (rngf() - 0.5f) * 0.5f, W_SMG, false);
        G.heli.shoot = G.heli.shoot < -0.3f ? 0.1f : 0.12f;
        if(rng() % 8 == 0) G.heli.shoot = 2.5f; // between bursts
    }
}

// --- The player --------------------------------------------------------------------------------------------------

static int nearest_car(float range) {
    int best = -1;
    float best_d = range * range;
    for(int i = 0; i < MAX_CARS; i++) {
        Car* c = &G.cars[i];
        if(!c->active || c->health <= 0) continue;
        float cx[3], cy[3], d = 1e18f;
        int n = car_circles(c, cx, cy);
        for(int k = 0; k < n; k++) {
            float e = dist2(cx[k], cy[k], G.p.x, G.p.y);
            if(e < d) d = e;
        }
        if(d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

static void enter_car(int i) {
    Car* c = &G.cars[i];
    if(c->driver == DRIVER_AI || c->driver == DRIVER_COP) {
        // Drag the driver out.
        int k = ped_spawn(c->driver == DRIVER_COP ? PED_COP : PED_CIVIL, c->x + m_cos(c->a + PI / 2) * 10, c->y + m_sin(c->a + PI / 2) * 10);
        if(k >= 0 && c->driver == DRIVER_AI) {
            G.peds[k].state = PS_FLEE;
            G.peds[k].timer = 5;
        }
    }
    if(c->police) add_wanted(G.p.wanted < 2 ? 2 - G.p.wanted : 0);
    if(!c->parked || c->driver != DRIVER_NONE) G.cars_stolen++;
    c->driver = DRIVER_PLAYER;
    c->parked = false;
    G.p.car = i;
    if(!c->radio) c->radio = (uint8_t)(1 + rng() % (uint32_t)audio_stations());
    G.station = c->radio - 1;
    audio_radio(G.station);
    G.radio_banner = 3;
    show_msg(gtf_car_models[c->model].name);
}

static void exit_car(void) {
    Car* c = &G.cars[G.p.car];
    float ca = m_cos(c->a + PI / 2), sa = m_sin(c->a + PI / 2);
    bool out = false;
    for(int side = 1; side >= -1 && !out; side -= 2) {
        float x = c->x + ca * 11 * side, y = c->y + sa * 11 * side;
        if(tile_walkable(map_at(x, y))) {
            G.p.x = x;
            G.p.y = y;
            out = true;
        }
    }
    if(!out) {
        float x, y;
        if(!nearest_tile(c->x, c->y, 2, TM(T_FOOT) | TM(T_PARK) | TM(T_STREET) | TM(T_ROAD), &x, &y)) {
            show_msg("Get closer to the shore");
            return;
        }
        G.p.x = x;
        G.p.y = y;
    }
    c->driver = DRIVER_NONE;
    c->parked = true;
    G.p.car = -1;
    audio_radio(-1);
    audio_engine(0);
}

// Shooting from behind the back is hard to aim with a keyboard, so the gun locks on to the
// nearest threat (or anyone) roughly in front of you.
static float auto_aim(float a) {
    float best = 1e9f, aim = a;
    for(int i = 0; i < MAX_PEDS; i++) {
        const Ped* q = &G.peds[i];
        if(!q->active || q->health <= 0) continue;
        float dx = q->x - G.p.x, dy = q->y - G.p.y, d = m_sqrt(dx * dx + dy * dy);
        if(d > 170 || d < 1) continue;
        float off = m_abs(m_wrap_angle(m_atan2(dy, dx) - a));
        if(off > 0.45f) continue;
        float score = d * (1 + off * 3) * (q->kind == PED_CIVIL ? 1.6f : 1.0f);
        if(score < best) {
            best = score;
            aim = m_atan2(dy, dx);
        }
    }
    if(G.heli.active) {
        float dx = G.heli.x - G.p.x, dy = G.heli.y - G.p.y, d = m_sqrt(dx * dx + dy * dy);
        if(d < 200 && m_abs(m_wrap_angle(m_atan2(dy, dx) - a)) < 0.6f && d < best) aim = m_atan2(dy, dx);
    }
    return aim;
}

static void update_player(float dt) {
    Player* p = &G.p;
    uint32_t k = G.keys;
    if(p->fire_cd > 0) p->fire_cd -= dt;
    if(p->hurt > 0) p->hurt -= dt;
    if(G.pressed & KEY_ENTER) {
        if(p->car >= 0) {
            if(m_abs(G.cars[p->car].vx) + m_abs(G.cars[p->car].vy) < 30) exit_car();
        } else {
            int c = nearest_car(ENTER_RANGE);
            if(c >= 0) enter_car(c);
        }
    }
    if(G.pressed & KEY_WEAPON) {
        for(int n = 1; n <= W_COUNT; n++) {
            int w = (p->weapon + n) % W_COUNT;
            if(w == W_FIST || p->ammo[w] > 0) {
                p->weapon = (uint8_t)w;
                break;
            }
        }
    }
    if(p->car >= 0) {
        Car* c = &G.cars[p->car];
        float throttle = (k & KEY_UP ? 1.0f : 0) - (k & KEY_DOWN ? 1.0f : 0);
        float steer = (k & KEY_RIGHT ? 1.0f : 0) - (k & KEY_LEFT ? 1.0f : 0);
        drive(p->car, throttle, steer, (k & KEY_BRAKE) != 0, dt);
        p->x = c->x;
        p->y = c->y;
        p->a = c->a;
        audio_engine(m_sqrt(c->vx * c->vx + c->vy * c->vy) / car_top(c));
        if(G.pressed & KEY_RADIO) {
            int n = audio_stations();
            G.station = G.station + 1 >= n ? -1 : G.station + 1;
            c->radio = (uint8_t)(G.station + 1);
            audio_radio(G.station);
            G.radio_banner = 3;
        }
        return;
    }
    // On foot, behind-the-back controls: left and right turn (so does the mouse), up walks on,
    // down steps back, Shift runs.
    float turn = (k & KEY_RIGHT ? 1.0f : 0) - (k & KEY_LEFT ? 1.0f : 0);
    p->a = m_wrap_angle(p->a + turn * 3.2f * dt + G.mouse_dx * 0.0045f);
    G.mouse_dx = 0;
    float move = (k & KEY_UP ? 1.0f : 0) - (k & KEY_DOWN ? 0.55f : 0);
    if(move != 0) {
        float speed = ((k & KEY_BRAKE) && move > 0 ? RUN_SPEED : WALK_SPEED) * move;
        float nx = p->x + m_cos(p->a) * speed * dt, ny = p->y + m_sin(p->a) * speed * dt;
        if(tile_walkable(map_at(nx, ny))) {
            p->x = nx;
            p->y = ny;
        } else if(tile_walkable(map_at(nx, p->y))) {
            p->x = nx;
        } else if(tile_walkable(map_at(p->x, ny))) {
            p->y = ny;
        }
        p->anim += dt * m_abs(speed) / 30;
    }
    if((k & KEY_FIRE) && p->fire_cd <= 0) {
        uint8_t w = p->weapon;
        if(w != W_FIST && p->ammo[w] == 0) w = p->weapon = W_FIST;
        p->fire_cd = WEAPONS[w].delay;
        if(w == W_FIST) {
            // A punch: whoever's right in front of you.
            float fx = p->x + m_cos(p->a) * 7, fy = p->y + m_sin(p->a) * 7;
            for(int i = 0; i < MAX_PEDS; i++) {
                Ped* q = &G.peds[i];
                if(!q->active || q->health <= 0 || dist2(q->x, q->y, fx, fy) > 6 * 6) continue;
                q->health -= 30;
                sfx_hit();
                if(q->health <= 0) kill_ped(q, true);
                else if(q->kind == PED_CIVIL) panic(q->x, q->y, 30);
                break;
            }
        } else {
            p->ammo[w]--;
            fire(p->x, p->y, auto_aim(p->a), w, true);
            if(G.p.wanted == 0) {
                // Shooting in front of a cop is a crime.
                for(int i = 0; i < MAX_PEDS; i++) {
                    if(G.peds[i].active && G.peds[i].kind == PED_COP && dist2(G.peds[i].x, G.peds[i].y, p->x, p->y) < 150 * 150) add_wanted(1);
                }
            }
        }
    }
}

// --- Pickups ---------------------------------------------------------------------------------------------------

static void add_pickup(uint8_t type, uint8_t value, float x, float y) {
    for(int i = 0; i < MAX_PICKUPS; i++) {
        Pickup* u = &G.pickups[i];
        if(u->active) continue;
        float px, py;
        if(!nearest_tile(x, y, 10, TM(T_FOOT) | TM(T_STREET) | TM(T_PARK), &px, &py)) return;
        u->active = true;
        u->type = type;
        u->value = value;
        u->x = px;
        u->y = py;
        u->respawn = 0;
        return;
    }
}

static void place_pickups(void) {
    mem_set(G.pickups, 0, sizeof(G.pickups));
    static const uint8_t ROTATION[] = {W_PISTOL, W_SMG, W_SHOTGUN, W_PISTOL, W_ROCKET, W_SMG};
    for(int i = 0; i < GTF_WEAPON_COUNT && i < 6; i++) {
        add_pickup(PU_WEAPON, ROTATION[i % 6], PTX(gtf_weapon_spots[i]) * TILE + TILE / 2.0f, PTY(gtf_weapon_spots[i]) * TILE + TILE / 2.0f);
    }
    int hospitals = 0, police = 0, guns = 0;
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        if(gtf_shops[i].type == 3 && hospitals < 5) {
            add_pickup(PU_HEALTH, 0, PTX(gtf_shops[i]) * TILE + TILE / 2.0f, PTY(gtf_shops[i]) * TILE + TILE / 2.0f);
            hospitals++;
        } else if(gtf_shops[i].type == 4 && police < 6) {
            add_pickup(PU_ARMOR, 0, PTX(gtf_shops[i]) * TILE + TILE / 2.0f, PTY(gtf_shops[i]) * TILE + TILE / 2.0f);
            police++;
        } else if(gtf_shops[i].type == 0 && guns < 6) {
            add_pickup(PU_WEAPON, guns % 2 ? W_SHOTGUN : W_PISTOL, PTX(gtf_shops[i]) * TILE + TILE / 2.0f, PTY(gtf_shops[i]) * TILE + TILE / 2.0f);
            guns++;
        }
    }
    static const char* const BRIBES[] = {"Mitte", "Kreuzberg", "Neukoelln", "Friedrichshain", "Prenzlauer Berg", "Wedding", "Schoeneberg", "Charlottenburg"};
    for(int i = 0; i < 8; i++) {
        float x, y;
        if(place_xy(BRIBES[i], &x, &y)) add_pickup(PU_BRIBE, 0, x, y);
    }
}

static void update_pickups(float dt) {
    for(int i = 0; i < MAX_PICKUPS; i++) {
        Pickup* u = &G.pickups[i];
        if(!u->active) continue;
        if(u->respawn > 0) {
            u->respawn -= dt;
            continue;
        }
        if(dist2(u->x, u->y, G.p.x, G.p.y) > 9 * 9) continue;
        switch(u->type) {
        case PU_WEAPON: {
            int a = G.p.ammo[u->value] + WEAPONS[u->value].ammo_pickup;
            G.p.ammo[u->value] = (uint16_t)(a > 999 ? 999 : a);
            G.p.weapon = u->value;
            show_msg(WEAPONS[u->value].name);
            break;
        }
        case PU_HEALTH:
            if(G.p.health >= 100) continue;
            G.p.health = 100;
            show_msg("Health");
            break;
        case PU_ARMOR:
            if(G.p.armor >= 100) continue;
            G.p.armor = 100;
            show_msg("Body armor");
            break;
        case PU_BRIBE:
            if(G.p.wanted == 0) continue;
            set_wanted(G.p.wanted - 1);
            show_msg("Bribe! One star less");
            break;
        }
        sfx_pickup();
        u->respawn = u->type == PU_BRIBE ? 120 : 60;
    }
}

// --- Particles and the camera -------------------------------------------------------------------------------

static void update_particles(float dt) {
    for(int i = 0; i < MAX_PARTS; i++) {
        Particle* p = &G.parts[i];
        if(!p->active) continue;
        p->life -= dt;
        if(p->life <= 0) {
            p->active = false;
            continue;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->vx -= p->vx * 2 * dt;
        p->vy -= p->vy * 2 * dt;
    }
}

static void update_camera(float dt) {
    float tx = G.p.x, ty = G.p.y;
    if(G.p.car >= 0) {
        tx += G.cars[G.p.car].vx * 0.45f;
        ty += G.cars[G.p.car].vy * 0.45f;
    }
    float k = 1 - m_clamp(5 * dt, 0, 1);
    G.cam_x = tx + (G.cam_x - tx) * k;
    G.cam_y = ty + (G.cam_y - ty) * k;
    G.cam_x = m_clamp(G.cam_x, SW / 2, WORLD_W - SW / 2);
    G.cam_y = m_clamp(G.cam_y, SH / 2, WORLD_H - SH / 2);
    if(G.shake > 0) G.shake -= dt;
}

// --- Wanted level: cooling off ----------------------------------------------------------------------------------

static void update_wanted(float dt) {
    if(G.p.wanted == 0) return;
    bool seen = G.heli.active && G.p.wanted >= 3;
    for(int i = 0; i < MAX_CARS && !seen; i++) {
        if(G.cars[i].active && G.cars[i].driver == DRIVER_COP && dist2(G.cars[i].x, G.cars[i].y, G.p.x, G.p.y) < 240 * 240) seen = true;
    }
    for(int i = 0; i < MAX_PEDS && !seen; i++) {
        if(G.peds[i].active && G.peds[i].kind == PED_COP && G.peds[i].health > 0 && dist2(G.peds[i].x, G.peds[i].y, G.p.x, G.p.y) < 200 * 200) seen = true;
    }
    if(seen) {
        G.p.wanted_cool = 0;
    } else {
        G.p.wanted_cool += dt;
        if(G.p.wanted_cool > 10) set_wanted(G.p.wanted - 1);
    }
}


// --- Shops, robberies and boats ---------------------------------------------------------------------------

#define SHOP_FOOD 1
#define ROB_TIME 3.0f

void shop_xy(int i, float* x, float* y) {
    float sx = PTX(gtf_shops[i]) * TILE + TILE / 2.0f, sy = PTY(gtf_shops[i]) * TILE + TILE / 2.0f;
    if(!nearest_tile(sx, sy, 6, TM(T_FOOT), x, y)) {
        *x = sx;
        *y = sy;
    }
}

int nearest_shop(uint8_t type, float x, float y, float* sx, float* sy) {
    int best = -1;
    float best_d = 1e18f;
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        if(gtf_shops[i].type != type) continue;
        float d = dist2(PTX(gtf_shops[i]) * TILE, PTY(gtf_shops[i]) * TILE, x, y);
        if(d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if(best >= 0 && sx) shop_xy(best, sx, sy);
    return best;
}

int nearest_pickup(uint8_t type, float x, float y) {
    int best = -1;
    float best_d = 1e18f;
    for(int i = 0; i < MAX_PICKUPS; i++) {
        Pickup* u = &G.pickups[i];
        if(!u->active || u->type != type || u->respawn > 0) continue;
        float d = dist2(u->x, u->y, x, y);
        if(d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

// Hold up a Spaeti: stand at its door with a gun out for three seconds.
static void update_robbery(float dt) {
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        if(G.shop_cool[i] > 0) G.shop_cool[i] -= dt;
    }
    // Lack & Go: drive in with the cops after you and come out a different colour.
    if(G.p.car >= 0 && G.p.wanted > 0) {
        float sx, sy;
        int i = nearest_shop(2, G.p.x, G.p.y, &sx, &sy);
        if(i >= 0 && dist2(sx, sy, G.p.x, G.p.y) < 20 * 20 && G.shop_cool[i] <= 0) {
            Car* c = &G.cars[G.p.car];
            if(G.p.money >= 100) {
                G.p.money -= 100;
                c->color = (uint8_t)((c->color + 1 + rng() % 10) % 12);
                if(c->health < 600) c->health = 600;
                set_wanted(0);
                show_msg("Lack & Go: new paint, no questions. $100");
                sfx_pickup();
            } else {
                show_msg("A respray costs $100");
            }
            G.shop_cool[i] = 8;
        }
    }
    int shop = -1;
    if(G.p.car < 0 && G.p.weapon != W_FIST && G.p.health > 0) {
        float sx, sy;
        int i = nearest_shop(SHOP_FOOD, G.p.x, G.p.y, &sx, &sy);
        if(i >= 0 && dist2(sx, sy, G.p.x, G.p.y) < 14 * 14 && G.shop_cool[i] <= 0) shop = i;
    }
    if(shop < 0 || shop != G.rob_shop) {
        G.rob_shop = shop;
        G.rob_hold = 0;
        return;
    }
    if(G.rob_hold == 0) {
        show_msg("Hands up! Emptying the till...");
        panic(G.p.x, G.p.y, 80);
    }
    G.rob_hold += dt;
    if(G.rob_hold >= ROB_TIME) {
        int cash = rng_range(150, 450);
        char buf[48] = "Robbed the till: ";
        fmt_money(buf + str_len(buf), cash);
        show_msg(buf);
        G.p.money += cash;
        G.robbed++;
        G.shop_cool[shop] = 90;
        G.rob_shop = -1;
        G.rob_hold = 0;
        sfx_pickup();
        add_wanted(G.p.wanted < 2 ? 2 - G.p.wanted : 1);
    }
}

// A few boats tied up at the piers nearest the player.
static void manage_boats(void) {
    int boats = 0;
    for(int i = 0; i < MAX_CARS; i++) {
        if(G.cars[i].active && car_is_boat(&G.cars[i])) boats++;
    }
    if(boats >= 3) return;
    for(int i = 0; i < GTF_PIER_COUNT && boats < 3; i++) {
        float px = PTX(gtf_piers[i]) * TILE + TILE / 2.0f, py = PTY(gtf_piers[i]) * TILE + TILE / 2.0f;
        float d = dist2(px, py, G.cam_x, G.cam_y);
        if(d > 520 * 520 || d < 260 * 260) continue;
        bool taken = false;
        for(int k = 0; k < MAX_CARS && !taken; k++) {
            if(G.cars[k].active && dist2(G.cars[k].x, G.cars[k].y, px, py) < 60 * 60) taken = true;
        }
        if(taken) continue;
        float wx, wy;
        if(!nearest_tile(px, py, 3, TM(T_WATER), &wx, &wy)) continue;
        static const uint8_t BOATS[] = {GTF_MODEL_SPREEKAHN, GTF_MODEL_PARTYFLOSS, GTF_MODEL_HAVEL_JET};
        int k = car_spawn(BOATS[rng() % 3], wx, wy, rngf() * 2 * PI, DRIVER_NONE);
        if(k >= 0) G.cars[k].parked = true;
        boats++;
    }
}

// --- Public ---------------------------------------------------------------------------------------------------------

void world_reset(float x, float y) {
    mem_set(G.cars, 0, sizeof(G.cars));
    mem_set(G.peds, 0, sizeof(G.peds));
    mem_set(G.bullets, 0, sizeof(G.bullets));
    mem_set(G.parts, 0, sizeof(G.parts));
    mem_set(&G.heli, 0, sizeof(G.heli));
    float px, py;
    if(nearest_tile(x, y, 30, TM(T_FOOT) | TM(T_STREET), &px, &py)) {
        x = px;
        y = py;
    }
    G.p.x = x;
    G.p.y = y;
    G.p.a = PI / 2;
    G.p.car = -1;
    G.p.health = 100;
    G.p.busted = 0;
    G.cam_x = x;
    G.cam_y = y;
    set_wanted(0);
    G.rob_shop = -1;
    G.rob_hold = 0;
    G.heli_down = G.tank_down = false;
    G.has_target = false;
    G.target_car = -1;
    G.p.hurt = 0;
    G.p.fire_cd = 0;
    place_pickups();
    G.area = NULL;
    audio_radio(-1);
    audio_engine(0);
    // Fill the streets on screen too, not just the edges.
    ring_min = 60;
    for(int k = 0; k < 60; k++) manage_population();
    ring_min = SPAWN_MIN;
    for(int k = 0; k < 40; k++) {
        float sx = x + (rngf() - 0.5f) * SW, sy = y + (rngf() - 0.5f) * SH;
        uint8_t t = map_at(sx, sy);
        if(t == T_FOOT) ped_spawn(PED_CIVIL, sx, sy);
    }
}

void world_update(float dt) {
    bool play = G.state == S_PLAY;
    G.time += dt;
    if(play) update_player(dt);
    update_field(dt);
    update_cars(dt);
    update_peds(dt);
    update_heli(dt);
    update_bullets(dt);
    update_pickups(dt);
    update_particles(dt);
    if(play) {
        update_wanted(dt);
        update_robbery(dt);
        update_camera(dt);
    }
    static float pop;
    pop += dt;
    if(pop > 0.25f) {
        pop = 0;
        manage_population();
        manage_boats();
    }
    if(G.msg_time > 0) G.msg_time -= dt;
    if(G.radio_banner > 0) G.radio_banner -= dt;
    if(!play) return;
    if(G.area_time > 0) G.area_time -= dt;
    const char* area = district_at(G.p.x, G.p.y);
    if(area != G.area) {
        G.area = area;
        G.area_time = 3;
    }
    if(G.p.busted > 0) G.p.busted -= dt;
    if(G.p.busted > 1.5f) {
        G.state = S_BUSTED;
        audio_radio(-1);
        audio_engine(0);
        if(G.p.car >= 0) G.p.car = -1;
    }
    if(G.p.health <= 0) {
        G.state = S_WASTED;
        audio_radio(-1);
        audio_engine(0);
    }
}
