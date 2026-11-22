// Renders the city at a few places to PPM files.
#include "../src/gfx.h"
#include <stdio.h>
Game G;
void plat_save(const void* d, int n) { (void)d; (void)n; }
int plat_load(void* d, int n) { (void)d; (void)n; return 0; }
static void dump(const char* name) {
  char p[256]; snprintf(p, sizeof p, "test/out/%s.ppm", name); FILE* f = fopen(p, "wb");
  fprintf(f, "P6\n%d %d\n255\n", SW, SH);
  for(int y = 0; y < SH; y++) for(int x = 0; x < SW; x++) { uint32_t c = fb[y][x]; fputc(C_R(c), f); fputc(C_G(c), f); fputc(C_B(c), f); }
  fclose(f); }
int main(void) {
  if(!map_load()) { printf("map failed\n"); return 1; }
  const char* places[] = {"Alexanderplatz", "Brandenburger Tor", "Kottbusser Tor", "Tempelhofer Feld", "Oberbaumbruecke", "Strandbad Wannsee"};
  for(int i = 0; i < 6; i++) {
    float x, y; place_xy(places[i], &x, &y); G.cam_x = x; G.cam_y = y; G.time = 1.0f + i; G.state = S_PLAY; G.p.car = -1; G.p.x = x; G.p.y = y; G.p.health = 100;
    render_world(); dump(places[i]); }
  printf("ok\n"); return 0; }
