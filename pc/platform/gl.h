// Desktop OpenGL behind src/gpu.h.
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef void* (*GLLoader)(const char* name);

bool gl_load(GLLoader load, void (*log)(const char* msg)); // false if a function is missing
void gl_resize(int w, int h);
void gl_offscreen(int w, int h); // tests: draw into an off-screen buffer of this size
void gl_read(void* rgba); // tests: read it back (bottom row first)
extern bool gl_failed; // a shader didn't compile or link
