// One frame in 3D: time of day, the camera, the city, everything in it, effects, then the HUD.
#include "render3d.h"
#include "gfx.h"

#define DRAW_DIST 3600.0f
#define ENTITY_DIST 700.0f
#define FOV 1.08f

extern const Col CAR_PAINT[12];

static bool ready;
static int fx_mesh = -1;
static M4 vp;
static V3 eye, look;
static float cam_yaw, cam_dist = 26, last_time;
static float hour = 16.6f; // late afternoon: golden hour soon
static V3 sun_dir;
#define SHADOW_RANGE 700.0f
static float frame[FRAME_VEC4S * 4];

// --- Time of day ----------------------------------------------------------------------------------------------

typedef struct {
    V3 horizon, zenith, sun, sky_amb, ground_amb, fog;
    float fog_density, exposure;
} Light;

static const Light DAY = {{0.72f, 0.82f, 0.95f}, {0.22f, 0.45f, 0.88f}, {2.6f, 2.45f, 2.2f}, {0.38f, 0.48f, 0.65f},
                          {0.28f, 0.25f, 0.22f}, {1, 1, 1}, 1.0f / 4200, 1.0f};
static const Light SUNSET = {{1.05f, 0.52f, 0.28f}, {0.22f, 0.26f, 0.52f}, {2.9f, 1.55f, 0.75f}, {0.34f, 0.32f, 0.45f},
                             {0.3f, 0.18f, 0.14f}, {1.0f, 0.95f, 0.95f}, 1.0f / 3300, 1.1f};
static const Light NIGHT = {{0.07f, 0.09f, 0.16f}, {0.01f, 0.02f, 0.05f}, {0.22f, 0.27f, 0.42f}, {0.07f, 0.09f, 0.15f},
                            {0.06f, 0.05f, 0.05f}, {1, 1, 1}, 1.0f / 2800, 1.5f};

static V3 lerp3(V3 a, V3 b, float t) {
    return v_lerp(a, b, t);
}

static Light blend(const Light* a, const Light* b, float t) {
    Light l;
    l.horizon = lerp3(a->horizon, b->horizon, t);
    l.zenith = lerp3(a->zenith, b->zenith, t);
    l.sun = lerp3(a->sun, b->sun, t);
    l.sky_amb = lerp3(a->sky_amb, b->sky_amb, t);
    l.ground_amb = lerp3(a->ground_amb, b->ground_amb, t);
    l.fog = lerp3(a->fog, b->fog, t);
    l.fog_density = a->fog_density + (b->fog_density - a->fog_density) * t;
    l.exposure = a->exposure + (b->exposure - a->exposure) * t;
    return l;
}

static float smooth(float e0, float e1, float x) {
    float t = m_clamp((x - e0) / (e1 - e0), 0, 1);
    return t * t * (3 - 2 * t);
}

static void set4(int i, float a, float b, float c, float d) {
    frame[i * 4] = a;
    frame[i * 4 + 1] = b;
    frame[i * 4 + 2] = c;
    frame[i * 4 + 3] = d;
}

static float flash_light(void);

static void sky_uniforms(void) {
    // The sun rises in the east (+x) at 6, is south (+z) at noon and sets in the west at 18.
    float ang = (hour - 6) / 12 * PI;
    float s = m_sin(ang);
    V3 sun = v_norm(v3(m_cos(ang), s * 0.9f, m_sin(ang) * 0.45f + 0.1f));
    float day = smooth(0.0f, 0.4f, s), dusk = smooth(-0.22f, 0.03f, s);
    Light l = blend(&SUNSET, &DAY, day);
    l = blend(&NIGHT, &l, dusk);
    float night = 1 - dusk;
    V3 dir = sun;
    if(s < -0.05f) dir = v_norm(v3(-m_cos(ang), 0.6f, 0.3f)); // the moon
    // Long shadows at sunset, but never lower than about 9 degrees so streets aren't all dark.
    sun_dir = dir;
    if(sun_dir.y < 0.16f) sun_dir = v_norm(v3(sun_dir.x, 0.16f, sun_dir.z));
    set4(0, eye.x, eye.y, eye.z, G.time);
    set4(1, sun_dir.x, sun_dir.y, sun_dir.z, night);
    set4(2, l.sun.x, l.sun.y, l.sun.z, l.fog_density);
    set4(3, l.sky_amb.x, l.sky_amb.y, l.sky_amb.z, l.exposure);
    set4(4, l.ground_amb.x, l.ground_amb.y, l.ground_amb.z, 0);
    set4(5, l.fog.x, l.fog.y, l.fog.z, night);
    set4(6, l.horizon.x, l.horizon.y, l.horizon.z, 0.5f);
    set4(7, l.zenith.x, l.zenith.y, l.zenith.z, 0);
    float f = flash_light();
    set4(8, f, f * 0.55f, f * 0.22f, 0);
    set4(9, 0, 0, 0, 0);
}

// --- Camera -------------------------------------------------------------------------------------------------

static float ground_at(float x, float y) {
    return ground_height(x, y);
}

static float angle_towards(float from, float to, float k) {
    return m_wrap_angle(from + m_wrap_angle(to - from) * k);
}

// Pull the camera in front of any building between it and what it's looking at.
static V3 clear_view(V3 focus, V3 want) {
    V3 best = want;
    for(int i = 1; i <= 24; i++) {
        V3 p = v_lerp(focus, want, i / 24.0f);
        float roof = roof_height((int)p.x / TILE, (int)p.z / TILE);
        if(roof > 0 && p.y < roof + 1.5f) {
            best = v_lerp(focus, want, (i - 1.5f) / 24.0f);
            if(best.y < focus.y + 2) best.y = focus.y + 2;
            break;
        }
    }
    return best;
}

static void update_camera(float dt) {
    float k = m_clamp(dt * 3.5f, 0, 1);
    if(G.state == S_TITLE || G.state == S_MENU || G.state == S_BRIEF || G.state == S_END) {
        // A slow helicopter shot around the landmark of the moment.
        float a = G.time * 0.06f;
        V3 c = v3(G.cam_x, 0, G.cam_y);
        eye = v3(c.x + m_cos(a) * 480, 250 + m_sin(G.time * 0.13f) * 60, c.z + m_sin(a) * 480);
        look = v3(c.x, 70, c.z);
        cam_yaw = a + PI;
        return;
    }
    float px = G.p.x, py = G.p.y, heading = G.p.a, speed = 0;
    bool in_car = G.p.car >= 0;
    if(in_car) {
        const Car* c = &G.cars[G.p.car];
        heading = c->a;
        float fwd = c->vx * m_cos(c->a) + c->vy * m_sin(c->a);
        speed = m_abs(fwd);
        // Reversing: keep looking the way the car faces.
        if(fwd < -8) heading = c->a;
    }
    if(G.state == S_WASTED || G.state == S_BUSTED) {
        cam_yaw += dt * 0.4f;
    } else if(G.state == S_PLAY) {
        cam_yaw = angle_towards(cam_yaw, heading, in_car ? m_clamp(dt * 2.6f, 0, 1) : m_clamp(dt * 4.5f, 0, 1));
    }
    float want_dist = in_car ? 26 + speed * 0.045f : 16;
    if(in_car && car_is_boat(&G.cars[G.p.car])) want_dist += 6;
    cam_dist += (want_dist - cam_dist) * k;
    float height = in_car ? 8.5f + speed * 0.012f : 7.5f;
    float base = ground_at(px, py);
    if(in_car && car_is_boat(&G.cars[G.p.car])) base = -2.2f;
    V3 focus = v3(px, base + (in_car ? 4.5f : 5), py);
    V3 dir = v3(m_cos(cam_yaw), 0, m_sin(cam_yaw));
    V3 want = v3(focus.x - dir.x * cam_dist, focus.y + height, focus.z - dir.z * cam_dist);
    eye = clear_view(focus, want);
    look = v3(focus.x + dir.x * 10, focus.y + 1.5f, focus.z + dir.z * 10);
}

void render3d_set_hour(float h) {
    hour = h;
}

float render3d_yaw(void) {
    return cam_yaw;
}

bool render3d_project(float x, float y, float h, float* sx, float* sy) {
    float u, v;
    if(!m_project(vp, v3(x, h, y), &u, &v)) return false;
    *sx = u * SW;
    *sy = v * SH;
    return true;
}

// --- Effects (one mesh rebuilt every frame) -----------------------------------------------------------

static float flash_light(void) {
    float f = 0;
    for(int i = 0; i < MAX_PARTS; i++) {
        const Particle* p = &G.parts[i];
        if(!p->active || p->type != P_FLASH || p->max < 0.2f) continue;
        float dx = p->x - look.x, dz = p->y - look.z;
        float d = m_sqrt(dx * dx + dz * dz);
        f += (p->life / p->max) * 2.2f / (1 + d * d / 4000);
    }
    return f > 2.5f ? 2.5f : f;
}

static bool near(float x, float y, float r) {
    float dx = x - eye.x, dz = y - eye.z;
    return dx * dx + dz * dz < r * r;
}

static void build_fx(V3 right, V3 up) {
    mb_begin();
    float night = frame[1 * 4 + 3];
    // Blob shadows under cars and people.
    for(int i = 0; i < MAX_CARS; i++) {
        const Car* c = &G.cars[i];
        if(!c->active || !near(c->x, c->y, ENTITY_DIST) || car_is_boat(c)) continue;
        float g = ground_at(c->x, c->y) + 0.08f;
        mb_flat(c->x, g, c->y, c->tank ? 14 : 8.5f, c->a, c->tank ? 23 : 16, cola(0, 0, 0, 0.45f), MAT_PLAIN);
        // Headlights on the road at night.
        if(night > 0.05f && c->driver != DRIVER_NONE && c->health > 0) {
            float ca = m_cos(c->a), sa = m_sin(c->a);
            mb_flat(c->x + ca * 22, g + 0.02f, c->y + sa * 22, 11, c->a, 28, cola(1, 0.9f, 0.7f, 0.22f * night), MAT_LIGHT);
        }
    }
    for(int i = 0; i < MAX_PEDS; i++) {
        const Ped* p = &G.peds[i];
        if(!p->active || p->health <= 0 || !near(p->x, p->y, ENTITY_DIST * 0.6f)) continue;
        mb_flat(p->x, ground_at(p->x, p->y) + 0.08f, p->y, 2.6f, 0, 2.6f, cola(0, 0, 0, 0.35f), MAT_PLAIN);
    }
    if(G.p.car < 0 && G.state != S_TITLE && G.state != S_MENU && G.state != S_BRIEF) {
        mb_flat(G.p.x, ground_at(G.p.x, G.p.y) + 0.08f, G.p.y, 2.8f, 0, 2.8f, cola(0, 0, 0, 0.4f), MAT_PLAIN);
    }
    // Particles.
    for(int i = 0; i < MAX_PARTS; i++) {
        const Particle* p = &G.parts[i];
        if(!p->active || !near(p->x, p->y, ENTITY_DIST)) continue;
        float t = p->life / p->max, g = ground_at(p->x, p->y);
        switch(p->type) {
        case P_SCORCH:
            mb_flat(p->x, g + 0.1f, p->y, 18, i, 18, cola(0.03f, 0.03f, 0.03f, 0.75f * t), MAT_PLAIN);
            break;
        case P_BLOOD:
            mb_flat(p->x, g + 0.11f, p->y, 4.5f, i, 5, cola(0.35f, 0.02f, 0.02f, 0.9f * (t < 0.2f ? t * 5 : 1)), MAT_PLAIN);
            break;
        case P_SKID:
            mb_flat(p->x, g + 0.09f, p->y, 1.2f, 0, 1.2f, cola(0.05f, 0.05f, 0.05f, 0.5f * t), MAT_PLAIN);
            break;
        case P_SMOKE:
            mb_billboard(v3(p->x, g + 3 + (1 - t) * 14, p->y), 2.5f + (1 - t) * 6, right, up, cola(0.35f, 0.35f, 0.36f, 0.5f * t), MAT_PLAIN);
            break;
        case P_FIRE:
            mb_billboard(v3(p->x, g + 2 + (1 - t) * 6, p->y), 1.5f + t * 3, right, up,
                         t > 0.5f ? cola(1, 0.85f, 0.4f, t) : cola(1, 0.35f, 0.08f, t), MAT_LIGHT);
            break;
        case P_SPARK:
            mb_billboard(v3(p->x, g + 3, p->y), 0.5f, right, up, cola(1, 0.9f, 0.5f, 1), MAT_LIGHT);
            break;
        case P_FLASH:
            mb_billboard(v3(p->x, g + 4, p->y), 4 + (1 - t) * (p->max > 0.2f ? 30 : 3), right, up, cola(1, 0.85f, 0.5f, t * 0.9f), MAT_LIGHT);
            break;
        case P_WATER:
            mb_billboard(v3(p->x, -1.5f + (1 - t) * 2, p->y), 1.2f, right, up, cola(0.85f, 0.92f, 1, t), MAT_LIGHT);
            break;
        }
    }
    // Bullets: short bright tracers.
    for(int i = 0; i < MAX_BULLETS; i++) {
        const Bullet* b = &G.bullets[i];
        if(!b->active) continue;
        float a = m_atan2(b->vy, b->vx), g = ground_at(b->x, b->y) + 4.5f;
        if(b->weapon == W_ROCKET) {
            mb_billboard(v3(b->x, g, b->y), 1.6f, right, up, cola(1, 0.7f, 0.3f, 1), MAT_LIGHT);
        } else {
            mb_flat(b->x, g, b->y, 0.5f, a, 7, cola(1, 0.95f, 0.6f, 0.9f), MAT_LIGHT);
        }
    }
    // Shop signs: glowing rings at Spaeti doors ($) and Lack & Go (respray).
    for(int i = 0; i < GTF_SHOP_COUNT; i++) {
        uint8_t t = gtf_shops[i].type;
        if(t != 1 && t != 2) continue;
        float x, y;
        if(!near(PTX(gtf_shops[i]) * TILE, PTY(gtf_shops[i]) * TILE, 400)) continue;
        shop_xy(i, &x, &y);
        Col c = G.shop_cool[i] > 0 ? cola(0.5f, 0.5f, 0.5f, 0.35f) : t == 1 ? cola(0.3f, 1, 0.45f, 0.5f) : cola(1, 0.35f, 0.8f, 0.5f);
        mb_flat(x, ground_at(x, y) + 0.12f, y, 9, G.time, 9, c, MAT_LIGHT);
    }
    // GPS arrows on the road ahead.
    int from;
    const int16_t *px, *py;
    int n = nav_path(&from, &px, &py);
    if(n && G.state == S_PLAY) {
        int k;
        nav_active(&k, NULL, NULL);
        Col c = k == NAV_WAYPOINT ? cola(0.8f, 0.4f, 1, 0.55f) : cola(1, 0.8f, 0.2f, 0.55f);
        for(int i = from + 2; i + 1 < n && i < from + 44; i += 2) {
            float x = nav_cell_x(px[i]), z = nav_cell_x(py[i]);
            float a = m_atan2(nav_cell_x(py[i + 1]) - z, nav_cell_x(px[i + 1]) - x);
            // Put it on the road part of the cell.
            int ctx = (int)(x / TILE), cty = (int)(z / TILE);
            for(int k = 0; k < 4; k++) {
                int ttx = ctx - (k & 1), tty = cty - (k >> 1);
                uint8_t t = map_tile(ttx, tty);
                if(t == T_ROAD || t == T_STREET) {
                    x = ttx * TILE + TILE / 2.0f;
                    z = tty * TILE + TILE / 2.0f;
                    break;
                }
            }
            float ca = m_cos(a), sa = m_sin(a), y = ground_at(x, z) + 0.2f;
            // A chevron: two arms meeting at the front.
            for(int side = -1; side <= 1; side += 2) {
                float bx = x - ca * 5 - sa * 7 * side, bz = z - sa * 5 + ca * 7 * side;
                float mx = (x + ca * 5 + bx) / 2, mz = (z + sa * 5 + bz) / 2;
                float arm = m_atan2((z + sa * 5) - bz, (x + ca * 5) - bx);
                mb_flat(mx, y, mz, 2.2f, arm, 12.4f, c, MAT_LIGHT);
            }
        }
    }
    fx_mesh = mb_upload(fx_mesh);
}

// --- Traffic lights (rebuilt every frame, since they change) ------------------------------------------

static int signal_mesh = -1;

static void build_signals(void) {
    static const int8_t DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
    mb_begin();
    int cx = (int)(look.x / TILE), cy = (int)(look.z / TILE);
    const int R = 24;
    for(int ty = cy - R; ty <= cy + R; ty++) {
        for(int tx = cx - R; tx <= cx + R; tx++) {
            if(!junction(tx, ty) || !junction_lights(tx, ty)) continue;
            for(int k = 0; k < 4; k++) {
                int nx = tx + DX[k], ny = ty + DY[k];
                uint8_t nt = map_tile(nx, ny);
                if((nt != T_ROAD && nt != T_STREET) || junction(nx, ny)) continue;
                // Traffic coming from that side heads the other way; its signal stands on its right.
                int dd = (k + 2) % 4;
                float rx = (float)-DY[dd], ry = (float)DX[dd];
                float px = tx * TILE + TILE / 2.0f + DX[k] * (TILE / 2.0f + 2) + rx * (TILE / 2.0f - 3);
                float pz = ty * TILE + TILE / 2.0f + DY[k] * (TILE / 2.0f + 2) + ry * (TILE / 2.0f - 3);
                float g = ground_height(px, pz);
                Col pole = col(0.2f, 0.22f, 0.22f);
                mb_box(v3(px - 0.4f, g, pz - 0.4f), v3(px + 0.4f, g + 15, pz + 0.4f), pole, MAT_PLAIN);
                mb_box(v3(px - 1.2f, g + 13, pz - 1.2f), v3(px + 1.2f, g + 21, pz + 1.2f), col(0.08f, 0.08f, 0.09f), MAT_PLAIN);
                int st = light_state(tx, ty, dd);
                // Lamps on the face towards the oncoming traffic.
                float fx = px + DX[k] * 1.3f, fz = pz + DY[k] * 1.3f;
                static const float LAMP_Y[3] = {19.5f, 17, 14.5f};
                static const Col LAMP_C[3] = {{1, 0.12f, 0.08f, 1}, {1, 0.65f, 0.1f, 1}, {0.2f, 1, 0.4f, 1}};
                for(int l = 0; l < 3; l++) {
                    bool lit = (l == 0 && st == LIGHT_RED) || (l == 1 && st == LIGHT_AMBER) || (l == 2 && st == LIGHT_GREEN);
                    Col c = LAMP_C[l];
                    if(!lit) c = col(c.r * 0.12f, c.g * 0.12f, c.b * 0.12f);
                    mb_box(v3(fx - 0.7f, g + LAMP_Y[l] - 0.7f, fz - 0.7f), v3(fx + 0.7f, g + LAMP_Y[l] + 0.7f, fz + 0.7f), c, MAT_LIGHT);
                }
            }
        }
    }
    signal_mesh = mb_upload(signal_mesh);
}

// --- The frame ---------------------------------------------------------------------------------------------------

static Col shirt_of(const Ped* p) {
    if(p->kind == PED_COP) return col(0.12f, 0.16f, 0.32f);
    if(p->kind == PED_TARGET) return col(0.85f, 0.12f, 0.12f);
    return CAR_PAINT[(p->look * 5 + 3) % 12];
}

static Col pants_of(const Ped* p) {
    static const Col PANTS[4] = {{0.15f, 0.2f, 0.35f, 1}, {0.12f, 0.12f, 0.13f, 1}, {0.45f, 0.38f, 0.28f, 1}, {0.3f, 0.3f, 0.32f, 1}};
    if(p->kind == PED_COP) return col(0.1f, 0.12f, 0.25f);
    return PANTS[(p->look >> 3) & 3];
}

// Everything solid; drawn once from the sun for shadows and once from the camera.
static void draw_scene(V3 view_pos, V3 fwd, float dist, bool attract) {
    city_draw(view_pos, fwd, dist);
    draw_landmarks(view_pos);
    for(int i = 0; i < MAX_CARS; i++) {
        const Car* c = &G.cars[i];
        if(!c->active || !near(c->x, c->y, ENTITY_DIST)) continue;
        float y = car_is_boat(c) ? -2.2f + m_sin(G.time * 2 + i) * 0.25f : ground_at(c->x, c->y);
        draw_car3d(i, y);
    }
    for(int i = 0; i < MAX_PEDS; i++) {
        const Ped* p = &G.peds[i];
        if(!p->active || !near(p->x, p->y, ENTITY_DIST * 0.6f)) continue;
        draw_ped3d(p->x, ground_at(p->x, p->y), p->y, p->a, p->anim, shirt_of(p), pants_of(p), p->look, p->health <= 0, p->kind == PED_COP);
    }
    if(!attract && G.p.car < 0) {
        draw_ped3d(G.p.x, ground_at(G.p.x, G.p.y), G.p.y, G.p.a, G.p.anim, col(0.95f, 0.72f, 0.12f), col(0.14f, 0.18f, 0.3f), 1, G.p.health <= 0, false);
    }
    if(G.heli.active) draw_heli3d(G.heli.x, 180, G.heli.y, G.heli.a, G.time * 25);
}

void render3d_frame(void) {
    if(!ready) {
        gpu_init(SHADER_WORLD_VS, SHADER_WORLD_FS, SHADER_SKY_VS, SHADER_SKY_FS, SHADER_UI_VS, SHADER_UI_FS, SHADER_SHADOW_VS, SHADER_SHADOW_FS);
        models_init();
        ready = true;
        last_time = G.time;
    }
    float dt = G.time - last_time;
    if(dt < 0 || dt > 0.25f) dt = 0.016f;
    last_time = G.time;
    bool attract = G.state == S_TITLE || G.state == S_MENU || G.state == S_BRIEF || G.state == S_END;
    if(attract) hour = 17.4f;
    else hour += dt / 50; // an hour every 50 seconds
    if(hour >= 24) hour -= 24;

    update_camera(dt);
    float w = (float)gpu_width(), h = (float)gpu_height();
    M4 proj = m_perspective(FOV, h > 0 ? w / h : 16.0f / 9, 2.0f, 12000);
    M4 view = m_look_at(eye, look, v3(0, 1, 0));
    vp = m_mul(proj, view);
    M4 inv = m_inverse(vp);
    sky_uniforms();
    V3 fwd = v_norm(v_sub(look, eye));
    V3 right = v_norm(v_cross(fwd, v3(0, 1, 0))), up = v_cross(right, fwd);

    // The sun's view: an orthographic box around the point ahead of the camera, snapped to
    // whole shadow-map texels so the edges don't crawl as you move.
    V3 centre = v3(look.x + fwd.x * SHADOW_RANGE * 0.45f, 0, look.z + fwd.z * SHADOW_RANGE * 0.45f);
    float texel = SHADOW_RANGE * 2 / 2048;
    M4 lview = m_look_at(v_add(centre, v_scale(sun_dir, 3000)), centre, v3(0, 1, 0));
    float lx = lview.m[12], ly = lview.m[13];
    lview.m[12] = (float)(long)(lx / texel) * texel;
    lview.m[13] = (float)(long)(ly / texel) * texel;
    M4 light_vp = m_mul(m_ortho(-SHADOW_RANGE, SHADOW_RANGE, -SHADOW_RANGE, SHADOW_RANGE, 1, 5000), lview);
    gpu_shadow_begin(light_vp.m);
    draw_scene(centre, v3(0, 0, 0), SHADOW_RANGE * 1.2f, attract);
    gpu_shadow_end();

    gpu_begin(frame, vp.m, inv.m, light_vp.m);
    draw_scene(eye, fwd, DRAW_DIST, attract);
    for(int i = 0; i < MAX_PICKUPS; i++) {
        const Pickup* u = &G.pickups[i];
        if(!u->active || u->respawn > 0 || !near(u->x, u->y, 400)) continue;
        draw_pickup3d(u->type, u->x, ground_at(u->x, u->y), u->y, G.time + i);
    }

    build_signals();
    {
        static const float ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        static const float W1[4] = {1, 1, 1, 1};
        if(signal_mesh >= 0) gpu_draw(signal_mesh, ID, W1, DRAW_OPAQUE);
    }
    build_fx(right, up);
    static const float IDENT[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static const float WHITE[4] = {1, 1, 1, 1};
    if(fx_mesh >= 0) gpu_draw(fx_mesh, IDENT, WHITE, DRAW_BLEND);
    // The mission objective: a column of light, like a flare.
    if(!attract && G.mode == MODE_STORY && G.has_target) {
        float g = ground_at(G.tx, G.ty);
        float pulse = 0.28f + m_sin(G.time * 4) * 0.06f;
        draw_marker3d(G.tx, g, G.ty, 14, 160, cola(1, 0.8f, 0.15f, pulse));
        draw_marker3d(G.tx, g, G.ty, 15, 1.5f, cola(1, 0.85f, 0.2f, 0.8f));
    }
}
