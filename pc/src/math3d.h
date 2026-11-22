// Vectors and 4x4 matrices (column-major, like OpenGL). The world's ground is the GL x/z
// plane: map x is GL x, map y is GL z, and height is GL y.
#pragma once

#include "game.h"

typedef struct {
    float x, y, z;
} V3;

typedef struct {
    float m[16];
} M4;

static inline V3 v3(float x, float y, float z) {
    V3 v = {x, y, z};
    return v;
}
static inline V3 v_add(V3 a, V3 b) {
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}
static inline V3 v_sub(V3 a, V3 b) {
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}
static inline V3 v_scale(V3 a, float k) {
    return v3(a.x * k, a.y * k, a.z * k);
}
static inline float v_dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline V3 v_cross(V3 a, V3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float v_len(V3 a) {
    return m_sqrt(v_dot(a, a));
}
static inline V3 v_norm(V3 a) {
    float l = v_len(a);
    return l > 1e-6f ? v_scale(a, 1 / l) : v3(0, 1, 0);
}
static inline V3 v_lerp(V3 a, V3 b, float t) {
    return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
}

static inline M4 m_identity(void) {
    M4 r = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    return r;
}

static inline M4 m_mul(M4 a, M4 b) {
    M4 r;
    for(int c = 0; c < 4; c++) {
        for(int rr = 0; rr < 4; rr++) {
            float s = 0;
            for(int k = 0; k < 4; k++) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    }
    return r;
}

static inline M4 m_perspective(float fovy, float aspect, float n, float f) {
    float t = m_sin(fovy / 2) / m_cos(fovy / 2);
    M4 r = {{0}};
    r.m[0] = 1 / (aspect * t);
    r.m[5] = 1 / t;
    r.m[10] = -(f + n) / (f - n);
    r.m[11] = -1;
    r.m[14] = -2 * f * n / (f - n);
    return r;
}

static inline M4 m_ortho(float l, float r, float b, float t, float n, float f) {
    M4 m = m_identity();
    m.m[0] = 2 / (r - l);
    m.m[5] = 2 / (t - b);
    m.m[10] = -2 / (f - n);
    m.m[12] = -(r + l) / (r - l);
    m.m[13] = -(t + b) / (t - b);
    m.m[14] = -(f + n) / (f - n);
    return m;
}

static inline M4 m_look_at(V3 eye, V3 at, V3 up) {
    V3 f = v_norm(v_sub(at, eye)), s = v_norm(v_cross(f, up)), u = v_cross(s, f);
    M4 r = m_identity();
    r.m[0] = s.x;
    r.m[4] = s.y;
    r.m[8] = s.z;
    r.m[1] = u.x;
    r.m[5] = u.y;
    r.m[9] = u.z;
    r.m[2] = -f.x;
    r.m[6] = -f.y;
    r.m[10] = -f.z;
    r.m[12] = -v_dot(s, eye);
    r.m[13] = -v_dot(u, eye);
    r.m[14] = v_dot(f, eye);
    return r;
}

// Placed at (x, y, z), turned by yaw about the up axis (map heading a: yaw = -a so that the
// model's +x points along the heading), then scaled.
static inline M4 m_place(float x, float y, float z, float heading, float sx, float sy, float sz) {
    float c = m_cos(heading), s = m_sin(heading);
    // Model +x -> (c, 0, s) in GL (the map heading), model +z -> (-s, 0, c), +y up.
    M4 r = {{c * sx, 0, s * sx, 0, 0, sy, 0, 0, -s * sz, 0, c * sz, 0, x, y, z, 1}};
    return r;
}

// Rotation about the model's own z axis (its side axis), applied before m_place: for
// swinging legs and tilting.
static inline M4 m_pitch(float a) {
    float c = m_cos(a), s = m_sin(a);
    M4 r = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    return r;
}

static inline M4 m_translate(float x, float y, float z) {
    M4 r = m_identity();
    r.m[12] = x;
    r.m[13] = y;
    r.m[14] = z;
    return r;
}

// General 4x4 inverse (for turning screen positions back into view rays for the sky).
static inline M4 m_inverse(M4 a) {
    const float* m = a.m;
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    M4 r;
    float k = det != 0 ? 1 / det : 0;
    for(int i = 0; i < 16; i++) r.m[i] = inv[i] * k;
    return r;
}

// World point to screen (0..1, 0..1, y down); false if behind the camera.
static inline bool m_project(M4 vp, V3 p, float* sx, float* sy) {
    const float* m = vp.m;
    float x = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
    float y = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
    float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
    if(w < 0.1f) return false;
    *sx = (x / w) * 0.5f + 0.5f;
    *sy = 0.5f - (y / w) * 0.5f;
    return true;
}
