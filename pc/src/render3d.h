// The 3D renderer: city chunks, models, camera, sky and effects.
#pragma once

#include "gpu.h"
#include "math3d.h"

enum {
    MAT_PLAIN, // lit colour
    MAT_FACADE, // walls with windows and shop fronts
    MAT_ASPHALT,
    MAT_WATER,
    MAT_LIGHT, // unlit, glows at night; tinted by the draw call
    MAT_GRASS,
    MAT_ROOF,
    MAT_PAINT, // car paint / clothes: the draw call's tint colour, glossy
    MAT_GLASS,
    MAT_PAVING,
    MAT_LEAVES,
    MAT_CONCRETE, // walls without windows
    MAT_BRICK,
    MAT_CURTAIN, // a glass office tower
    MAT_PANEL, // Plattenbau
    MAT_INDUSTRIAL,
    MAT_STONE,
    MAT_HOUSE, // plaster, but no shop fronts
};

extern const char* const SHADER_WORLD_VS;
extern const char* const SHADER_WORLD_FS;
extern const char* const SHADER_SKY_VS;
extern const char* const SHADER_SKY_FS;
extern const char* const SHADER_UI_VS;
extern const char* const SHADER_UI_FS;
extern const char* const SHADER_SHADOW_VS;
extern const char* const SHADER_SHADOW_FS;

typedef struct {
    float r, g, b, a;
} Col;

static inline Col col(float r, float g, float b) {
    Col c = {r, g, b, 1};
    return c;
}
static inline Col cola(float r, float g, float b, float a) {
    Col c = {r, g, b, a};
    return c;
}

// --- Mesh building (one scratch buffer, uploaded when done) -------------------------------------------

void mb_begin(void);
int mb_verts(void);
void mb_vert(V3 p, V3 n, Col c, int mat);
void mb_quad(V3 a, V3 b, V3 c, V3 d, V3 n, Col cl, int mat); // a b c d around the edge
void mb_box(V3 lo, V3 hi, Col c, int mat);
// A box whose top is pulled in by (ix, iz) on each side: car cabins, roofs.
void mb_taper(V3 lo, V3 hi, float ix_front, float ix_back, float iz, Col c, int mat, Col top, int top_mat);
void mb_cylinder(V3 base, float r0, float r1, float h, int sides, Col c, int mat, bool caps);
void mb_sphere(V3 centre, float r, int rings, int sides, Col c, int mat);
// A camera-facing quad (for effects): centre, half size, camera right and up.
void mb_billboard(V3 centre, float size, V3 right, V3 up, Col c, int mat);
void mb_flat(float x, float y, float z, float size, float angle, float len, Col c, int mat); // on the ground
int mb_upload(int id); // returns the GPU mesh id (or -1 if empty)

// --- City --------------------------------------------------------------------------------------------------

float ground_height(float x, float y); // the height of the ground (or water) at a map point
float roof_height(int tx, int ty); // 0 where there's no building
void city_reset(void);
void city_draw(V3 eye, V3 fwd, float draw_dist);

// --- Models -------------------------------------------------------------------------------------------------

void models_init(void);
void draw_car3d(int i, float y);
void draw_ped3d(float x, float y, float z, float a, float anim, Col shirt, Col pants, int look, bool dead, bool cop);
void draw_heli3d(float x, float y, float z, float a, float rotor);
void draw_pickup3d(int type, float x, float y, float z, float t);
void draw_marker3d(float x, float y, float z, float radius, float height, Col c);
void draw_landmarks(V3 eye);

void render3d_frame(void);
// A map point at height h to HUD layout coordinates; false if it's behind the camera.
bool render3d_project(float x, float y, float h, float* sx, float* sy);
float render3d_yaw(void); // the camera's heading, for the radar
void render3d_set_hour(float h); // tests
