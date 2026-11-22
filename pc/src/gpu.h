// The small GPU interface the 3D renderer draws through. platform/gl.c implements it with
// OpenGL 3.3 (Windows and the Linux test harness); web/shell.html implements it with WebGL2.
#pragma once

#include "game.h"

#ifdef GTF_WEB
#define GPU_IMPORT(name) __attribute__((import_module("env"), import_name(name)))
#else
#define GPU_IMPORT(name)
#endif

// One vertex: position, normal, colour with alpha, material (see shaders.c).
#define VERT_FLOATS 11

// Per-frame uniforms, as vec4s (see shaders.c for what each holds).
#define FRAME_VEC4S 10

enum { DRAW_OPAQUE, DRAW_BLEND, DRAW_ADD };

// Shader sources have no #version line: each platform adds its own.
GPU_IMPORT("gpu_init") void gpu_init(const char* world_vs, const char* world_fs, const char* sky_vs, const char* sky_fs,
                                     const char* ui_vs, const char* ui_fs, const char* shadow_vs, const char* shadow_fs);
// Creates (id < 0) or replaces a mesh of triangles; returns its id.
GPU_IMPORT("gpu_mesh") int gpu_mesh(int id, const float* verts, int count);
GPU_IMPORT("gpu_mesh_free") void gpu_mesh_free(int id);
// The sun's shadow map: draws between these two go into it (opaque ones only).
GPU_IMPORT("gpu_shadow_begin") void gpu_shadow_begin(const float* light_vp);
GPU_IMPORT("gpu_shadow_end") void gpu_shadow_end(void);
// Clears, draws the sky. frame: FRAME_VEC4S vec4s; vp, inv_vp and light_vp: column-major 4x4.
GPU_IMPORT("gpu_begin") void gpu_begin(const float* frame, const float* vp, const float* inv_vp, const float* light_vp);
GPU_IMPORT("gpu_draw") void gpu_draw(int id, const float* model, const float* tint, int mode);
// Draws the HUD (premultiplied RGBA, w x h) over everything and finishes the frame.
GPU_IMPORT("gpu_end") void gpu_end(const uint32_t* ui, int w, int h);
GPU_IMPORT("gpu_width") int gpu_width(void);
GPU_IMPORT("gpu_height") int gpu_height(void);
