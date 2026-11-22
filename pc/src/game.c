// The game loop and its screens: title, menu, briefing, play, pause, map and the rest.
#include "gfx.h"
#include "render3d.h"

Game G;

#define SAVE_MAGIC 0x31465447u // "GTF1"

typedef struct {
    uint32_t magic;
    int32_t saved; // missions passed
    int32_t money;
    int32_t robbed, cars_stolen, peds_killed, cops_killed;
    uint16_t ammo[W_COUNT];
} SaveData;

static int replay; // the mission picked on the menu's replay row
static int return_state; // where the map and the controls screen go back to
static int prev_state = -1;

// --- Saving -----------------------------------------------------------------------------------------------

void save_game(void) {
    SaveData s;
    mem_set(&s, 0, sizeof(s));
    s.magic = SAVE_MAGIC;
    s.saved = G.saved;
    s.money = (int32_t)G.p.money;
    s.robbed = G.robbed;
    s.cars_stolen = G.cars_stolen;
    s.peds_killed = G.peds_killed;
    s.cops_killed = G.cops_killed;
    for(int i = 0; i < W_COUNT; i++) s.ammo[i] = G.p.ammo[i];
    plat_save(&s, sizeof(s));
}

static void load_game(void) {
    SaveData s;
    mem_set(&s, 0, sizeof(s));
    if(plat_load(&s, sizeof(s)) != (int)sizeof(s) || s.magic != SAVE_MAGIC) return;
    G.saved = s.saved;
    G.p.money = s.money;
    G.robbed = s.robbed;
    G.cars_stolen = s.cars_stolen;
    G.peds_killed = s.peds_killed;
    G.cops_killed = s.cops_killed;
    for(int i = 0; i < W_COUNT; i++) G.p.ammo[i] = s.ammo[i];
}

// --- The title flyover -------------------------------------------------------------------------------------

static const char* const TOUR[] = {
    "Brandenburger Tor", "Potsdamer Platz", "Checkpoint Charlie", "Spittelmarkt", "Rotes Rathaus",
    "Alexanderplatz", "Hackescher Markt", "Oranienburger Tor", "Friedrichstrasse", "Reichstag",
};
#define TOUR_N (int)(sizeof(TOUR) / sizeof(TOUR[0]))
static int tour_leg;
static float tour_t;

static void tour_point(int i, float* x, float* y) {
    if(!place_xy(TOUR[i % TOUR_N], x, y)) {
        *x = WORLD_W / 2.0f;
        *y = WORLD_H / 2.0f;
    }
}

static void attract_camera(float dt) {
    float ax, ay, bx, by;
    tour_point(tour_leg, &ax, &ay);
    tour_point(tour_leg + 1, &bx, &by);
    float d = m_sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
    tour_t += dt * 38 / (d > 1 ? d : 1);
    if(tour_t >= 1) {
        tour_t -= 1;
        tour_leg = (tour_leg + 1) % TOUR_N;
    }
    // Smoothstep so it eases through each landmark.
    float t = tour_t * tour_t * (3 - 2 * tour_t);
    G.cam_x = ax + (bx - ax) * t;
    G.cam_y = ay + (by - ay) * t;
}

static void start_attract(void) {
    float x, y;
    tour_point(tour_leg, &x, &y);
    world_reset(x, y);
    // The player is "nowhere" while the city plays by itself.
    G.p.x = -5000;
    G.p.y = -5000;
    G.mode = MODE_FREE;
    G.has_target = false;
    audio_music(0); // the GTF theme
}

// --- Menus ---------------------------------------------------------------------------------------------------

static char item_story[64], item_replay[64];

const char* const* menu_items(int* n) {
    static const char* items[5];
    int count = mission_count();
    char* e;
    if(G.saved >= count) {
        str_cat(item_story, "");
        item_story[0] = 0;
        str_cat(item_story, "Story complete!");
    } else {
        item_story[0] = 0;
        e = str_cat(item_story, G.saved ? "Continue story: " : "New story: ");
        Mission m;
        mission_load(G.saved, &m);
        str_cat(e, m.title);
    }
    item_replay[0] = 0;
    e = str_cat(item_replay, "< Replay mission ");
    e = fmt_int(e, replay + 1);
    Mission m;
    if(mission_load(replay, &m)) str_cat(str_cat(e, ": "), m.title);
    str_cat(item_replay, " >");
    items[0] = item_story;
    items[1] = item_replay;
    items[2] = "Free roam";
    items[3] = "Controls";
    items[4] = "Quit";
#ifdef GTF_WEB
    *n = 4;
#else
    *n = 5;
#endif
    return items;
}

const char* const* pause_items(int* n) {
    static const char* items[5];
    items[0] = "Resume";
    items[1] = "City map and GPS";
    items[2] = nav_auto() ? "GPS to mission targets: on" : "GPS to mission targets: off";
    items[3] = "Controls";
    items[4] = "Quit to menu";
    *n = 5;
    return items;
}

static int max_replay(void) {
    int count = mission_count();
    int m = G.saved < count ? G.saved : count - 1;
    return m < 0 ? 0 : m;
}

static void to_menu(void) {
    save_game();
    G.state = S_MENU;
    G.sel = 0;
    start_attract();
}

static void start_free_roam(void) {
    G.mode = MODE_FREE;
    float x, y;
    if(!place_xy("Alexanderplatz", &x, &y)) {
        x = WORLD_W / 2.0f;
        y = WORLD_H / 2.0f;
    }
    world_reset(x, y);
    G.state = S_PLAY;
    audio_music(-1);
    show_msg("Free roam: the city is yours");
}

// Wasted or busted in free roam: wake up at a hospital, or walk out of a police station.
static void respawn(bool busted) {
    float x = G.p.x, y = G.p.y, sx, sy;
    if(nearest_shop(busted ? 4 : 3, x, y, &sx, &sy) >= 0) {
        x = sx;
        y = sy;
    }
    long fee = busted ? 250 : 150;
    G.p.money = G.p.money > fee ? G.p.money - fee : 0;
    if(busted) {
        for(int i = 0; i < W_COUNT; i++) G.p.ammo[i] = 0;
        G.p.weapon = W_FIST;
    }
    G.p.armor = 0;
    world_reset(x, y);
    G.state = S_PLAY;
    show_msg(busted ? "Released on bail. The cops kept your guns" : "Patched up. The hospital sent the bill");
}

static int nav(int sel, int n) {
    if(G.pressed & KEY_UP) sel = (sel + n - 1) % n;
    if(G.pressed & KEY_DOWN) sel = (sel + 1) % n;
    return sel;
}

#define OK (KEY_ENTER | KEY_FIRE)

// --- The frame ---------------------------------------------------------------------------------------------------

void game_init(uint32_t seed) {
    mem_set(&G, 0, sizeof(G));
    rng_seed(seed);
    map_load();
    audio_init();
    G.rob_shop = -1;
    G.station = -1;
    load_game();
    replay = max_replay();
    G.state = S_TITLE;
    start_attract();
}

void game_mouse(float dx) {
    if(G.state == S_PLAY) G.mouse_dx += dx;
}

bool game_wants_quit(void) {
    return G.quit;
}

void game_frame(float dt, uint32_t keys) {
    if(dt > 0.05f) dt = 0.05f;
    if(dt < 0) dt = 0;
    G.pressed = keys & ~G.keys;
    G.keys = keys;
    if(G.state != prev_state) {
        prev_state = G.state;
        G.state_time = 0;
    }
    G.state_time += dt;

    switch(G.state) {
    case S_TITLE:
        if(!G.photo) attract_camera(dt);
        G.keys = 0;
        world_update(dt);
        G.keys = keys;
        if(G.pressed & (OK | KEY_BACK)) {
            if(G.pressed & KEY_BACK) {
#ifndef GTF_WEB
                G.quit = true;
#endif
            } else {
                G.state = S_MENU;
                G.sel = 0;
            }
        }
        break;
    case S_MENU: {
        attract_camera(dt);
        G.keys = 0;
        world_update(dt);
        G.keys = keys;
        int n;
        menu_items(&n);
        G.sel = nav(G.sel, n);
        if(G.sel == 1) {
            if(G.pressed & KEY_LEFT) replay = replay > 0 ? replay - 1 : max_replay();
            if(G.pressed & KEY_RIGHT) replay = replay < max_replay() ? replay + 1 : 0;
        }
        if(G.pressed & KEY_BACK) G.state = S_TITLE;
        if(G.pressed & OK) {
            switch(G.sel) {
            case 0:
                story_start(G.saved < mission_count() ? G.saved : mission_count() - 1);
                break;
            case 1:
                story_start(replay);
                break;
            case 2:
                start_free_roam();
                break;
            case 3:
                return_state = S_MENU;
                G.state = S_CONTROLS;
                break;
            case 4:
                save_game();
                G.quit = true;
                break;
            }
        }
        break;
    }
    case S_BRIEF: {
        attract_camera(dt);
        G.keys = 0;
        world_update(dt);
        G.keys = keys;
        int pages;
        briefing_page(G.mission, G.page, &pages);
        if(G.pressed & KEY_BACK) {
            if(G.page > 0) G.page--;
            else G.state = S_MENU;
        } else if(G.pressed & OK) {
            if(G.page + 1 < pages) {
                G.page++;
            } else {
                audio_music(-1);
                story_continue();
            }
        }
        break;
    }
    case S_PLAY:
        if(G.pressed & KEY_BACK) {
            G.state = S_PAUSE;
            G.sel = 0;
            audio_engine(0);
            break;
        }
        if(G.pressed & KEY_MAP) {
            return_state = S_PLAY;
            G.map_x = G.p.x;
            G.map_y = G.p.y;
            G.map_pick = GTF_LANDMARK_COUNT;
            if(G.map_zoom < 3) G.map_zoom = 3;
            G.state = S_MAP;
            audio_engine(0);
            break;
        }
        world_update(dt);
        story_update(dt);
        nav_update(dt);
        break;
    case S_PAUSE: {
        int n;
        pause_items(&n);
        G.sel = nav(G.sel, n);
        if(G.pressed & KEY_BACK) {
            G.state = S_PLAY;
        } else if(G.pressed & OK) {
            switch(G.sel) {
            case 0:
                G.state = S_PLAY;
                break;
            case 1:
                return_state = S_PAUSE;
                G.map_x = G.p.x;
                G.map_y = G.p.y;
                G.map_pick = GTF_LANDMARK_COUNT;
                if(G.map_zoom < 3) G.map_zoom = 3;
                G.state = S_MAP;
                break;
            case 2:
                nav_set_auto(!nav_auto());
                break;
            case 3:
                return_state = S_PAUSE;
                G.state = S_CONTROLS;
                break;
            case 4:
                nav_clear();
                to_menu();
                break;
            }
        }
        break;
    }
    case S_MAP: {
        // Arrows move the cursor; Space and Shift zoom; Enter sets or clears a GPS waypoint;
        // Q jumps between landmarks; R turns mission routes on and off.
        static const float ZOOM_TILES[5] = {8, 4, 2, 1, 0.5f}; // tiles per HUD pixel
        float speed = 420 * ZOOM_TILES[G.map_zoom] * TILE * dt;
        if(keys & KEY_LEFT) G.map_x -= speed;
        if(keys & KEY_RIGHT) G.map_x += speed;
        if(keys & KEY_UP) G.map_y -= speed;
        if(keys & KEY_DOWN) G.map_y += speed;
        G.map_x = m_clamp(G.map_x, 0, WORLD_W);
        G.map_y = m_clamp(G.map_y, 0, WORLD_H);
        if((G.pressed & KEY_FIRE) && G.map_zoom < 4) G.map_zoom++;
        if((G.pressed & KEY_BRAKE) && G.map_zoom > 0) G.map_zoom--;
        if(G.pressed & KEY_WEAPON) {
            // Q steps through the landmarks, and after the last one back to you.
            G.map_pick = (G.map_pick + 1) % (GTF_LANDMARK_COUNT + 1);
            if(G.map_pick == GTF_LANDMARK_COUNT) {
                G.map_x = G.p.x;
                G.map_y = G.p.y;
                show_msg("You are here");
            } else {
                G.map_x = PTX(gtf_landmarks[G.map_pick]) * TILE + TILE / 2.0f;
                G.map_y = PTY(gtf_landmarks[G.map_pick]) * TILE + TILE / 2.0f;
                show_msg(gtf_landmarks[G.map_pick].name);
            }
            if(G.map_zoom < 3) G.map_zoom = 3;
        }
        if(G.pressed & KEY_RADIO) {
            nav_set_auto(!nav_auto());
            show_msg(nav_auto() ? "GPS to mission targets: on" : "GPS to mission targets: off");
        }
        if(G.pressed & KEY_ENTER) {
            int k;
            float wx, wy;
            float pick = 12 * ZOOM_TILES[G.map_zoom] * TILE;
            if(nav_active(&k, &wx, &wy) && k == NAV_WAYPOINT && m_abs(wx - G.map_x) < pick && m_abs(wy - G.map_y) < pick) {
                nav_clear();
                show_msg("Waypoint removed");
            } else {
                nav_set(G.map_x, G.map_y, NAV_WAYPOINT);
                if(nav_active(NULL, NULL, NULL)) show_msg("Waypoint set: follow the GPS");
            }
        }
        G.time += dt;
        if(G.msg_time > 0) G.msg_time -= dt;
        if(G.pressed & (KEY_BACK | KEY_MAP)) G.state = return_state;
        break;
    }
    case S_CONTROLS:
        if(G.pressed & (KEY_BACK | OK)) G.state = return_state;
        break;
    case S_WASTED:
    case S_BUSTED:
        G.keys = 0;
        G.time += dt;
        if(G.state_time > 3.2f) {
            if(G.mode == MODE_STORY) {
                const char* why = G.state == S_WASTED ? "You were wasted" : "You were busted";
                int i = 0;
                for(; why[i]; i++) G.fail_reason[i] = why[i];
                G.fail_reason[i] = 0;
                set_wanted(0);
                G.state = S_FAILED;
            } else {
                respawn(G.state == S_BUSTED);
            }
        }
        break;
    case S_PASSED:
        G.time += dt;
        if(G.state_time > 0.8f) {
            if(G.pressed & OK) {
                if(G.mission + 1 < mission_count()) {
                    replay = max_replay();
                    story_start(G.mission + 1);
                    start_attract();
                } else {
                    G.state = S_END;
                }
            } else if(G.pressed & KEY_BACK) {
                replay = max_replay();
                to_menu();
            }
        }
        break;
    case S_FAILED:
        G.time += dt;
        if(G.state_time > 0.8f) {
            if(G.pressed & OK) story_continue();
            else if(G.pressed & KEY_BACK) to_menu();
        }
        break;
    case S_END:
        G.time += dt;
        if(G.state_time > 1 && (G.pressed & (OK | KEY_BACK))) to_menu();
        break;
    }

    render3d_frame();
    ui_clear();
    if(G.photo) {
        gpu_end(&fb[0][0], UW, UH);
        return;
    }
    if(G.state == S_PLAY || G.state == S_PAUSE || G.state == S_WASTED || G.state == S_BUSTED) render_hud();
    render_screen();
    gpu_end(&fb[0][0], UW, UH);
}
