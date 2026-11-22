// Building triangle meshes in one big scratch buffer, then handing them to the GPU.
#include "render3d.h"

#define MB_MAX 200000
static float buf[MB_MAX * VERT_FLOATS];
static int count;

void mb_begin(void) {
    count = 0;
}

int mb_verts(void) {
    return count;
}

void mb_vert(V3 p, V3 n, Col c, int mat) {
    if(count >= MB_MAX) return;
    float* v = buf + count * VERT_FLOATS;
    v[0] = p.x;
    v[1] = p.y;
    v[2] = p.z;
    v[3] = n.x;
    v[4] = n.y;
    v[5] = n.z;
    v[6] = c.r;
    v[7] = c.g;
    v[8] = c.b;
    v[9] = c.a;
    v[10] = (float)mat;
    count++;
}

void mb_quad(V3 a, V3 b, V3 c, V3 d, V3 n, Col cl, int mat) {
    mb_vert(a, n, cl, mat);
    mb_vert(b, n, cl, mat);
    mb_vert(c, n, cl, mat);
    mb_vert(a, n, cl, mat);
    mb_vert(c, n, cl, mat);
    mb_vert(d, n, cl, mat);
}

void mb_box(V3 lo, V3 hi, Col c, int mat) {
    mb_taper(lo, hi, 0, 0, 0, c, mat, c, mat);
}

void mb_taper(V3 lo, V3 hi, float ixf, float ixb, float iz, Col c, int mat, Col top, int top_mat) {
    // Bottom corners, then top corners pulled in.
    float x0 = lo.x, x1 = hi.x, z0 = lo.z, z1 = hi.z, y0 = lo.y, y1 = hi.y;
    float tx0 = x0 + ixb, tx1 = x1 - ixf, tz0 = z0 + iz, tz1 = z1 - iz;
    V3 b00 = v3(x0, y0, z0), b10 = v3(x1, y0, z0), b11 = v3(x1, y0, z1), b01 = v3(x0, y0, z1);
    V3 t00 = v3(tx0, y1, tz0), t10 = v3(tx1, y1, tz0), t11 = v3(tx1, y1, tz1), t01 = v3(tx0, y1, tz1);
    float h = y1 - y0;
    // Side normals lean outwards as much as the side leans in.
    mb_quad(b10, b11, t11, t10, v_norm(v3(h, ixf, 0)), c, mat); // front (+x)
    mb_quad(b01, b00, t00, t01, v_norm(v3(-h, ixb, 0)), c, mat); // back (-x)
    mb_quad(b11, b01, t01, t11, v_norm(v3(0, iz, h)), c, mat); // +z
    mb_quad(b00, b10, t10, t00, v_norm(v3(0, iz, -h)), c, mat); // -z
    mb_quad(t00, t10, t11, t01, v3(0, 1, 0), top, top_mat);
    mb_quad(b00, b01, b11, b10, v3(0, -1, 0), c, mat);
}

void mb_cylinder(V3 base, float r0, float r1, float h, int sides, Col c, int mat, bool caps) {
    for(int i = 0; i < sides; i++) {
        float a0 = 2 * PI * i / sides, a1 = 2 * PI * (i + 1) / sides, am = (a0 + a1) / 2;
        V3 p0 = v3(base.x + m_cos(a0) * r0, base.y, base.z + m_sin(a0) * r0);
        V3 p1 = v3(base.x + m_cos(a1) * r0, base.y, base.z + m_sin(a1) * r0);
        V3 q0 = v3(base.x + m_cos(a0) * r1, base.y + h, base.z + m_sin(a0) * r1);
        V3 q1 = v3(base.x + m_cos(a1) * r1, base.y + h, base.z + m_sin(a1) * r1);
        mb_quad(p0, p1, q1, q0, v_norm(v3(m_cos(am) * h, r0 - r1, m_sin(am) * h)), c, mat);
        if(caps) {
            V3 top = v3(base.x, base.y + h, base.z);
            mb_vert(top, v3(0, 1, 0), c, mat);
            mb_vert(q0, v3(0, 1, 0), c, mat);
            mb_vert(q1, v3(0, 1, 0), c, mat);
        }
    }
}

void mb_sphere(V3 c0, float r, int rings, int sides, Col c, int mat) {
    for(int j = 0; j < rings; j++) {
        float b0 = -PI / 2 + PI * j / rings, b1 = -PI / 2 + PI * (j + 1) / rings;
        for(int i = 0; i < sides; i++) {
            float a0 = 2 * PI * i / sides, a1 = 2 * PI * (i + 1) / sides;
            V3 n00 = v3(m_cos(b0) * m_cos(a0), m_sin(b0), m_cos(b0) * m_sin(a0));
            V3 n10 = v3(m_cos(b0) * m_cos(a1), m_sin(b0), m_cos(b0) * m_sin(a1));
            V3 n11 = v3(m_cos(b1) * m_cos(a1), m_sin(b1), m_cos(b1) * m_sin(a1));
            V3 n01 = v3(m_cos(b1) * m_cos(a0), m_sin(b1), m_cos(b1) * m_sin(a0));
            V3 nm = v_norm(v_add(v_add(n00, n10), v_add(n11, n01)));
            mb_quad(v_add(c0, v_scale(n00, r)), v_add(c0, v_scale(n10, r)), v_add(c0, v_scale(n11, r)), v_add(c0, v_scale(n01, r)), nm, c, mat);
        }
    }
}

void mb_billboard(V3 p, float s, V3 right, V3 up, Col c, int mat) {
    V3 r = v_scale(right, s), u = v_scale(up, s);
    V3 n = v_norm(v_cross(right, up));
    mb_quad(v_sub(v_sub(p, r), u), v_sub(v_add(p, r), u), v_add(v_add(p, r), u), v_add(v_sub(p, r), u), n, c, mat);
}

// A flat rectangle on the ground: width `size` across, length `len` along `angle`.
void mb_flat(float x, float y, float z, float size, float angle, float len, Col c, int mat) {
    float ca = m_cos(angle), sa = m_sin(angle);
    float lx = ca * len / 2, lz = sa * len / 2, wx = -sa * size / 2, wz = ca * size / 2;
    mb_quad(v3(x - lx - wx, y, z - lz - wz), v3(x + lx - wx, y, z + lz - wz), v3(x + lx + wx, y, z + lz + wz),
            v3(x - lx + wx, y, z - lz + wz), v3(0, 1, 0), c, mat);
}

int mb_upload(int id) {
    if(count == 0) {
        if(id >= 0) gpu_mesh_free(id);
        return -1;
    }
    return gpu_mesh(id, buf, count);
}
