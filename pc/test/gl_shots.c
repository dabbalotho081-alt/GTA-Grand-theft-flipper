// Runs the real game headless on Mesa (EGL, desktop OpenGL 3.3) and saves screenshots.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game.h"
#include "../src/render3d.h"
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
    printf("%s\n", name);
    fflush(stdout);
}
static int16_t ab[1600];
static void run(float secs, uint32_t keys) {
    for(int i = 0; i < (int)(secs * 20); i++) { game_frame(1 / 20.0f, keys); game_audio(ab, 2400, 48000); }
}
static void tap(uint32_t k) { run(1 / 20.0f, k); run(2 / 20.0f, 0); }

// A long straight stretch of road near a place, and its direction.
static void road_near(const char* place, float* x, float* y, float* a) {
    float px, py; place_xy(place, &px, &py);
    int best = 0;
    for(int r = 0; r < 40 && !best; r++)
        for(int dy = -r; dy <= r && !best; dy++)
            for(int dx = -r; dx <= r && !best; dx++) {
                int tx = (int)px / TILE + dx, ty = (int)py / TILE + dy;
                if(map_tile(tx, ty) != T_ROAD) continue;
                int run_e = 0; while(run_e < 30 && map_tile(tx + run_e, ty) == T_ROAD) run_e++;
                int run_s = 0; while(run_s < 30 && map_tile(tx, ty + run_s) == T_ROAD) run_s++;
                if(run_e >= 12) { *x = tx * TILE + 8; *y = ty * TILE + 8; *a = 0; best = 1; }
                else if(run_s >= 12) { *x = tx * TILE + 8; *y = ty * TILE + 8; *a = PI / 2; best = 1; }
            }
}

static void drive_shot(const char* place, float hour, const char* name, uint32_t keys, float secs) {
    float x = 0, y = 0, a = 0;
    road_near(place, &x, &y, &a);
    if(G.p.car >= 0) { G.cars[G.p.car].active = false; G.p.car = -1; }
    int c = car_spawn(GTF_MODEL_AUTOBAHN_S, x, y, a, DRIVER_NONE);
    G.p.x = x + 4; G.p.y = y + 4;
    tap(KEY_ENTER);
    render3d_set_hour(hour);
    run(secs, keys);
    shot(name);
}

int main(int argc, char** argv) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (void*)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if(!eglInitialize(d, NULL, NULL)) { puts("no egl"); return 1; }
    eglBindAPI(EGL_OPENGL_API);
    EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, NULL, EGL_NO_CONTEXT, ctx_attr);
    if(!ctx || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { puts("no context"); return 1; }
    if(!gl_load(load, log_msg)) return 1;
    gl_offscreen(W, H);
    game_init(1234);
    if(argc > 1 && argv[1][0] == 'c') {
        // Photos of different kinds of Berlin from the helicopter camera.
        const char* places[] = {"Kottbusser Tor", "Prenzlauer Berg", "Potsdamer Platz", "Marzahn", "Berliner Dom", "Rotes Rathaus",
                                "Oberbaumbruecke", "Hauptbahnhof", "Olympiastadion", "Alexanderplatz"};
        G.photo = true;
        for(int k = 0; k < 10; k++) {
            float x, y;
            place_xy(places[k], &x, &y);
            G.cam_x = x;
            G.cam_y = y;
            world_reset(x, y);
            G.p.x = G.p.y = -5000;
            G.state = S_TITLE;
            G.time = 40 + k * 7;
            run(1.0f, 0);
            char name[64]; snprintf(name, sizeof name, "c%02d_%s", k, places[k]); for(char* c = name; *c; c++) if(*c == ' ') *c = '_';
            shot(name);
        }
        return 0;
    }
    if(argc > 1 && argv[1][0] == 's') {
        // Street level, on foot, with the city going about its business.
        const char* places[] = {"Kottbusser Tor", "Hermannplatz", "Rosenthaler Platz", "Kurfuerstendamm", "Alexanderplatz", "Warschauer Strasse"};
        tap(KEY_ENTER); tap(KEY_DOWN); tap(KEY_DOWN); tap(KEY_ENTER); run(0.5f, 0);
        for(int k = 0; k < 6; k++) {
            float x, y;
            place_xy(places[k], &x, &y);
            world_reset(x, y);
            G.state = S_PLAY;
            render3d_set_hour(k == 5 ? 20.5f : 15.5f + k);
            G.p.a = k * 1.3f;
            run(6, 0);
            char name[64]; snprintf(name, sizeof name, "s%d_%s", k, places[k]); for(char* c = name; *c; c++) if(*c == ' ') *c = '_';
            shot(name);
        }
        return 0;
    }
    if(argc > 1) {
        // Just the map: drive a little, open it, then scroll away from yourself.
        tap(KEY_ENTER); tap(KEY_DOWN); tap(KEY_DOWN); tap(KEY_ENTER); run(0.5f, 0);
        drive_shot("Alexanderplatz", 15.5f, "m01_drive", KEY_UP, 1.5f);
        tap(KEY_MAP); run(0.3f, 0); shot("m02_map_you");
        tap(KEY_FIRE); run(0.2f, 0); shot("m03_map_zoomed");
        run(1.2f, KEY_RIGHT | KEY_DOWN); shot("m04_map_scrolled");
        tap(KEY_WEAPON); run(0.2f, 0); shot("m05_map_back_to_you");
        return 0;
    }
    run(2, 0); shot("g01_title");
    if(gl_failed) { puts("shader errors"); return 1; }
    tap(KEY_ENTER); tap(KEY_DOWN); tap(KEY_DOWN); tap(KEY_ENTER); run(1, 0);
    render3d_set_hour(13); run(1, KEY_UP); shot("g02_foot_noon");
    drive_shot("Unter den Linden", 17.3f, "g03_drive_golden", KEY_UP, 2.5f);
    drive_shot("Alexanderplatz", 12.5f, "g04_drive_noon", KEY_UP, 2.5f);
    set_wanted(3);
    drive_shot("Kottbusser Tor", 18.2f, "g05_chase_sunset", KEY_UP, 4);
    set_wanted(0);
    drive_shot("Kurfuerstendamm", 21.5f, "g06_drive_night", KEY_UP, 2.5f);
    drive_shot("Potsdamer Platz", 23.0f, "g07_night2", KEY_UP | KEY_RIGHT, 1.5f);
    // Landmarks on foot.
    const char* places[] = {"Brandenburger Tor", "Fernsehturm", "Siegessaeule"};
    float dists[] = {400, 900, 450};
    for(int k = 0; k < 3; k++) {
        float x, y; place_xy(places[k], &x, &y);
        if(G.p.car >= 0) { G.cars[G.p.car].active = false; G.p.car = -1; }
        G.p.x = x - dists[k]; G.p.y = y + 20; G.p.a = 0;
        render3d_set_hour(16.8f);
        run(1.5f, 0);
        char name[64]; snprintf(name, sizeof name, "g%02d_%s", 8 + k, places[k]); for(char* c = name; *c; c++) if(*c == ' ') *c = '_';
        shot(name);
    }
    // GPS: a waypoint from Alexanderplatz to the Brandenburger Tor, the map, then driving it.
    {
        float bx, by;
        place_xy("Brandenburger Tor", &bx, &by);
        drive_shot("Alexanderplatz", 15.5f, "g11_gps_drive_start", 0, 0.3f);
        nav_set(bx, by, NAV_WAYPOINT);
        run(1.5f, 0);
        shot("g12_gps_route");
        tap(KEY_MAP); run(0.3f, 0); shot("g13_map_gps");
        tap(KEY_FIRE); tap(KEY_FIRE); run(0.3f, 0); shot("g14_map_street_level");
        tap(KEY_MAP);
    }
    printf("done, gl_failed=%d\n", gl_failed);
    return 0;
}
