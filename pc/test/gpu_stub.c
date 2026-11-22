// A GPU that does nothing, for logic tests that don't need pictures.
#include "../src/gpu.h"
static int next_id;
void gpu_init(const char* a, const char* b, const char* c, const char* d, const char* e, const char* f, const char* g, const char* h) {}
int gpu_mesh(int id, const float* v, int n) { return id >= 0 ? id : next_id++; }
void gpu_mesh_free(int id) {}
void gpu_shadow_begin(const float* m) {}
void gpu_shadow_end(void) {}
void gpu_begin(const float* f, const float* vp, const float* inv, const float* l) {}
void gpu_draw(int id, const float* m, const float* t, int mode) {}
void gpu_end(const uint32_t* ui, int w, int h) {}
int gpu_width(void) { return 1280; }
int gpu_height(void) { return 720; }
