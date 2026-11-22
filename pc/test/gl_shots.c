// Runs the real game headless on Mesa (EGL, desktop OpenGL 3.3) and saves screenshots.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game.h"
#include "../platform/gl.h"

#define W 1280
#define H 720
void plat_save(const void* d, int n) {}
int plat_load(void* d, int n) { return 0; }
static void log_msg(const char* m) { fprintf(stderr, "GL: %s\n", m); }
static void* load(const char* n) { return (void*)eglGetProcAddress(n); }

static unsigned char px[W * H * 4];
static void shot(const char* name) {
    gl_read(px);
    char path[256];
    snprintf(path, sizeof path, "test/out/%s.ppm", name);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for(int y = H - 1; y >= 0; y--)
        for(int x = 0; x < W; x++) fwrite(px + (y * W + x) * 4, 1, 3, f);
    fclose(f);
}
static int16_t ab[800];
static void run(float secs, uint32_t keys) {
    for(int i = 0; i < (int)(secs * 30); i++) { game_frame(1 / 30.0f, keys); game_audio(ab, 1600 / 2, 48000); }
}
static void tap(uint32_t k) { run(1 / 30.0f, k); run(2 / 30.0f, 0); }

int main(int argc, char** argv) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (void*)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if(!eglInitialize(d, NULL, NULL)) { puts("no egl"); return 1; }
    eglBindAPI(EGL_OPENGL_API);
    EGLint cfg_attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
    EGLConfig cfg; EGLint n;
    eglChooseConfig(d, cfg_attr, &cfg, 1, &n);
    EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, n ? cfg : NULL, EGL_NO_CONTEXT, ctx_attr);
    if(!ctx || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { puts("no context"); return 1; }
    if(!gl_load(load, log_msg)) return 1;
    gl_offscreen(W, H);
    game_init(1234);
    const char* only = argc > 1 ? argv[1] : "";
    run(2, 0); shot("g01_title");
    if(gl_failed) { puts("shader errors"); return 1; }
    tap(KEY_ENTER); run(0.5f, 0); shot("g02_menu");
    tap(KEY_DOWN); tap(KEY_DOWN); tap(KEY_ENTER); run(1.5f, 0); shot("g03_free_foot");
    // Get in the nearest car and drive.
    float best = 1e9; int bc = -1;
    for(int i = 0; i < MAX_CARS; i++) if(G.cars[i].active && !car_is_boat(&G.cars[i])) { float dx = G.cars[i].x - G.p.x, dy = G.cars[i].y - G.p.y; if(dx*dx+dy*dy < best) { best = dx*dx+dy*dy; bc = i; } }
    if(bc >= 0) { G.p.x = G.cars[bc].x + 6; G.p.y = G.cars[bc].y; tap(KEY_ENTER); }
    run(2.5f, KEY_UP); shot("g04_drive");
    run(1.0f, KEY_UP | KEY_LEFT); shot("g05_turn");
    set_wanted(3); run(4, KEY_UP); shot("g06_police");
    set_wanted(0);
    // Landmarks.
    const char* places[] = {"Brandenburger Tor", "Fernsehturm", "Siegessaeule", "Oberbaumbruecke"};
    for(int k = 0; k < 4; k++) {
        float x, y; place_xy(places[k], &x, &y);
        if(G.p.car >= 0) { G.cars[G.p.car].active = false; G.p.car = -1; }
        G.p.x = x - 120; G.p.y = y + 40; G.p.a = -0.3f;
        run(1.5f, 0);
        char name[64]; snprintf(name, sizeof name, "g%02d_%s", 7 + k, places[k]); for(char* c = name; *c; c++) if(*c == ' ') *c = '_';
        shot(name);
    }
    // Night.
    run(40, 0); shot("g11_later");
    tap(KEY_MAP); run(0.3f, 0); shot("g12_map");
    printf("done, gl_failed=%d\n", gl_failed);
    return 0;
}
