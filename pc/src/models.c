// Vehicles, people and props, built from boxes when the game starts, and Berlin's landmarks.
// Model space: +x is forward, +y up, +z the right-hand side; the origin is on the ground.
#include "render3d.h"
#include "landmark_pos.h"

static int car_mesh[GTF_CAR_MODEL_COUNT];
static int police_mesh, lightbar_mesh, tank_hull, tank_turret;
static int ped_upper[5], ped_leg;
static int heli_body, heli_rotor;
static int cube_mesh, ring_mesh;

// Landmarks: each its own mesh, built around the origin, placed and scaled when drawn.
typedef struct {
    int mesh;
    float x, z, scale;
} Landmark;
#define MAX_LANDMARKS 8
static Landmark landmarks[MAX_LANDMARKS];
static int landmark_count;


const Col CAR_PAINT[12] = {
    {0.78f, 0.16f, 0.16f, 1}, {0.16f, 0.35f, 0.75f, 1}, {0.90f, 0.78f, 0.24f, 1}, {0.24f, 0.59f, 0.31f, 1},
    {0.92f, 0.92f, 0.92f, 1}, {0.10f, 0.10f, 0.12f, 1}, {0.59f, 0.59f, 0.63f, 1}, {0.78f, 0.43f, 0.16f, 1},
    {0.47f, 0.20f, 0.55f, 1}, {0.35f, 0.67f, 0.78f, 1}, {0.67f, 0.12f, 0.27f, 1}, {0.39f, 0.31f, 0.24f, 1},
};

static Col dark(void) {
    return col(0.08f, 0.08f, 0.09f);
}

// --- Cars ---------------------------------------------------------------------------------------------------

typedef struct {
    float len, wid, body, cabin, cab_from, cab_to, ground;
} Shape;

static Shape shape_of(int m) {
    Shape s = {14, 7, 2.6f, 2.2f, -0.30f, 0.16f, 1.0f};
    const GTFCarModel* cm = &gtf_car_models[m];
    if(m == GTF_MODEL_LIEFERBLITZ || m == GTF_MODEL_BAUHOF || m == GTF_MODEL_STRASSENFEGER) {
        s.len = 16;
        s.wid = 7.6f;
        s.body = 5.6f;
        s.cabin = 0;
    } else if(m == GTF_MODEL_STRETCH || m == GTF_MODEL_KAISERLIMO) {
        s.len = 20;
        s.cab_from = -0.36f;
        s.cab_to = 0.2f;
    } else if(m == GTF_MODEL_GELAENDE_X || m == GTF_MODEL_MAUERBRECHER) {
        s.len = 15;
        s.wid = 7.6f;
        s.body = 3.4f;
        s.cabin = 2.6f;
        s.ground = 1.6f;
    } else if(cm->rarity >= 3 || m == GTF_MODEL_SPREE_COUPE || m == GTF_MODEL_TEMPELHOF_RS) {
        s.len = 14.5f;
        s.body = 2.1f;
        s.cabin = 1.7f;
        s.cab_from = -0.22f;
        s.cab_to = 0.12f;
        s.ground = 0.8f;
    } else if(m == GTF_MODEL_KIEZFLITZER || m == GTF_MODEL_STADTFLOH) {
        s.len = 11;
        s.wid = 6.4f;
        s.body = 2.7f;
        s.cabin = 2.3f;
        s.cab_from = -0.42f;
        s.cab_to = 0.12f;
    } else if(m == GTF_MODEL_KOMBI_90 || m == GTF_MODEL_KOMBI_GT || m == GTF_MODEL_FAMILIA) {
        s.cab_from = -0.46f; // estate: the roof runs to the back
    }
    if(m == GTF_MODEL_HAVEL_CABRIO || m == GTF_MODEL_KUDAMM_CABRIO) s.cabin = 0.01f;
    return s;
}

static void wheels(float len, float wid, float r) {
    for(int i = 0; i < 4; i++) {
        float x = (i < 2 ? 1 : -1) * len * 0.32f, z = (i & 1 ? 1 : -1) * (wid / 2 - 0.5f);
        mb_box(v3(x - r, 0, z - 0.75f), v3(x + r, r * 2, z + 0.75f), dark(), MAT_PLAIN);
        mb_box(v3(x - r * 0.5f, r * 0.5f, z - 0.8f), v3(x + r * 0.5f, r * 1.5f, z + 0.8f), col(0.6f, 0.6f, 0.62f), MAT_PLAIN);
    }
}

static void build_car(int m, bool police) {
    Shape s = shape_of(m);
    float L = s.len, W = s.wid, g = s.ground, top = g + s.body;
    Col paint = col(1, 1, 1);
    wheels(L, W, 1.5f);
    // Body, with a slightly lower bonnet.
    mb_box(v3(-L / 2, g, -W / 2), v3(L / 2, top - 0.3f, W / 2), paint, MAT_PAINT);
    mb_taper(v3(-L / 2, top - 0.3f, -W / 2), v3(L / 2, top, W / 2), 0.6f, 0.3f, 0.2f, paint, MAT_PAINT, paint, MAT_PAINT);
    if(s.cabin > 0.02f) {
        float x0 = L * s.cab_from, x1 = L * s.cab_to;
        mb_taper(v3(x0, top, -W / 2 + 0.4f), v3(x1, top + s.cabin, W / 2 - 0.4f), s.cabin * 0.9f, s.cabin * 0.5f, 0.5f, col(1, 1, 1), MAT_GLASS, paint, MAT_PAINT);
    } else if(s.body > 4) {
        // A van: windscreen and side windows on the front of the box.
        mb_box(v3(L / 2 - 0.05f, top - 2.4f, -W / 2 + 0.5f), v3(L / 2 + 0.05f, top - 0.6f, W / 2 - 0.5f), col(1, 1, 1), MAT_GLASS);
        mb_box(v3(L / 2 - 3.5f, top - 2.4f, -W / 2 - 0.05f), v3(L / 2 - 0.6f, top - 0.6f, W / 2 + 0.05f), col(1, 1, 1), MAT_GLASS);
    } else {
        // A convertible: a windscreen, seats.
        mb_taper(v3(L * 0.12f, top, -W / 2 + 0.5f), v3(L * 0.16f, top + 1.6f, W / 2 - 0.5f), 0.6f, 0, 0, col(1, 1, 1), MAT_GLASS, col(1, 1, 1), MAT_GLASS);
        mb_box(v3(-L * 0.2f, top - 0.3f, -W / 2 + 1), v3(L * 0.05f, top + 0.9f, W / 2 - 1), col(0.25f, 0.15f, 0.1f), MAT_PLAIN);
    }
    // Bumpers and lights.
    mb_box(v3(L / 2 - 0.2f, g - 0.1f, -W / 2), v3(L / 2 + 0.3f, g + 0.8f, W / 2), dark(), MAT_PLAIN);
    mb_box(v3(-L / 2 - 0.3f, g - 0.1f, -W / 2), v3(-L / 2 + 0.2f, g + 0.8f, W / 2), dark(), MAT_PLAIN);
    for(int side = -1; side <= 1; side += 2) {
        float z = side * (W / 2 - 1.2f);
        mb_box(v3(L / 2 - 0.1f, top - 1.3f, z - 0.8f), v3(L / 2 + 0.15f, top - 0.6f, z + 0.8f), col(1, 0.96f, 0.85f), MAT_LIGHT);
        mb_box(v3(-L / 2 - 0.15f, top - 1.3f, z - 0.8f), v3(-L / 2 + 0.1f, top - 0.6f, z + 0.8f), col(0.95f, 0.08f, 0.06f), MAT_LIGHT);
    }
    if(police) {
        // Berlin blue down the sides, and "POLIZEI" in spirit.
        Col blue = col(0.12f, 0.25f, 0.62f);
        mb_box(v3(-L / 2, g + 0.6f, -W / 2 - 0.06f), v3(L / 2, g + 1.4f, -W / 2 + 0.02f), blue, MAT_PLAIN);
        mb_box(v3(-L / 2, g + 0.6f, W / 2 - 0.02f), v3(L / 2, g + 1.4f, W / 2 + 0.06f), blue, MAT_PLAIN);
        mb_box(v3(L * 0.05f - 2, g + 0.2f, -W / 2 - 0.06f), v3(L * 0.05f + 2, top - 0.4f, -W / 2 + 0.02f), blue, MAT_PLAIN);
        mb_box(v3(L * 0.05f - 2, g + 0.2f, W / 2 - 0.02f), v3(L * 0.05f + 2, top - 0.4f, W / 2 + 0.06f), blue, MAT_PLAIN);
    }
}

static void build_bike(void) {
    wheels(9.5f, 1.4f, 1.4f);
    mb_box(v3(-3.5f, 1.4f, -0.4f), v3(3.5f, 2.4f, 0.4f), dark(), MAT_PLAIN);
    mb_taper(v3(-0.5f, 2.2f, -1.0f), v3(2.6f, 3.6f, 1.0f), 0.6f, 0.4f, 0.3f, col(1, 1, 1), MAT_PAINT, col(1, 1, 1), MAT_PAINT);
    mb_box(v3(-2.8f, 2.4f, -0.8f), v3(-0.4f, 3.2f, 0.8f), col(0.12f, 0.1f, 0.1f), MAT_PLAIN);
    mb_box(v3(3.2f, 3.4f, -1.6f), v3(3.5f, 3.7f, 1.6f), dark(), MAT_PLAIN); // handlebars
    mb_box(v3(3.6f, 2.6f, -0.4f), v3(3.9f, 3.2f, 0.4f), col(1, 0.96f, 0.85f), MAT_LIGHT);
}

static void build_boat(int m) {
    bool raft = m == GTF_MODEL_PARTYFLOSS;
    float L = raft ? 22 : 17, W = raft ? 10 : 7;
    // The hull widens towards the deck and juts out at the bow.
    mb_taper(v3(-L / 2, -1.5f, -W / 2 + 1), v3(L * 0.25f, 2, W / 2 - 1), -L * 0.2f, -0.4f, -1, col(0.95f, 0.95f, 0.93f), MAT_PLAIN,
             col(0.62f, 0.46f, 0.30f), MAT_PLAIN);
    mb_box(v3(-L / 2 - 0.4f, 1.2f, -W / 2 - 0.05f), v3(L * 0.45f, 1.8f, W / 2 + 0.05f), col(1, 1, 1), MAT_PAINT); // a stripe
    if(raft) {
        mb_box(v3(-L * 0.35f, 2, -W / 2 + 1), v3(L * 0.2f, 2.3f, W / 2 - 1), col(0.5f, 0.38f, 0.25f), MAT_PLAIN);
        mb_taper(v3(-L * 0.3f, 2.3f, -W / 2 + 1.5f), v3(L * 0.1f, 7, W / 2 - 1.5f), 1, 1, 2.5f, col(1, 1, 1), MAT_PAINT, col(1, 1, 1), MAT_PAINT);
        for(int i = 0; i < 6; i++) mb_box(v3(-L * 0.3f + i * 2.5f, 7, -0.3f), v3(-L * 0.3f + i * 2.5f + 0.8f, 7.6f, 0.3f), col(1, 0.5f, 0.2f + i * 0.1f), MAT_LIGHT);
    } else {
        mb_taper(v3(-L * 0.25f, 2, -W / 2 + 1.2f), v3(L * 0.1f, 4.6f, W / 2 - 1.2f), 1.6f, 0.4f, 0.4f, col(1, 1, 1), MAT_GLASS,
                 col(0.95f, 0.95f, 0.93f), MAT_PLAIN);
    }
}

static void build_tank(void) {
    Col olive = col(0.36f, 0.40f, 0.26f);
    mb_box(v3(-10, 0, -6.5f), v3(10, 3, -3.5f), dark(), MAT_PLAIN);
    mb_box(v3(-10, 0, 3.5f), v3(10, 3, 6.5f), dark(), MAT_PLAIN);
    mb_taper(v3(-10.5f, 2.5f, -6.2f), v3(10.5f, 5.5f, 6.2f), 2.5f, 1, 0.5f, olive, MAT_PLAIN, olive, MAT_PLAIN);
    tank_hull = mb_upload(-1);
    mb_begin();
    mb_taper(v3(-5, 5.5f, -4.5f), v3(4, 8.5f, 4.5f), 1.5f, 0.5f, 1, olive, MAT_PLAIN, olive, MAT_PLAIN);
    mb_cylinder(v3(0, 8.5f, 0), 1, 1, 1.4f, 6, olive, MAT_PLAIN, true);
    mb_box(v3(3.5f, 6.4f, -0.5f), v3(17, 7.4f, 0.5f), col(0.3f, 0.33f, 0.22f), MAT_PLAIN);
    tank_turret = mb_upload(-1);
}

// --- People ------------------------------------------------------------------------------------------------

static const Col SKINS[4] = {{0.47f, 0.31f, 0.22f, 1}, {0.92f, 0.76f, 0.63f, 1}, {0.78f, 0.59f, 0.43f, 1}, {0.62f, 0.44f, 0.32f, 1}};

static void build_upper(Col skin, int hat) {
    Col cloth = col(1, 1, 1);
    mb_taper(v3(-0.7f, 2.6f, -1.15f), v3(0.7f, 5.0f, 1.15f), 0, 0, -0.1f, cloth, MAT_PAINT, cloth, MAT_PAINT);
    for(int side = -1; side <= 1; side += 2) {
        float z = side * 1.5f;
        mb_box(v3(-0.35f, 3.0f, z - 0.3f), v3(0.35f, 4.9f, z + 0.3f), cloth, MAT_PAINT);
        mb_box(v3(-0.3f, 2.5f, z - 0.28f), v3(0.3f, 3.0f, z + 0.28f), skin, MAT_PLAIN);
    }
    mb_box(v3(-0.25f, 5.0f, -0.3f), v3(0.25f, 5.3f, 0.3f), skin, MAT_PLAIN);
    mb_box(v3(-0.65f, 5.2f, -0.6f), v3(0.65f, 6.5f, 0.6f), skin, MAT_PLAIN);
    if(hat == 1) {
        mb_box(v3(-0.75f, 6.3f, -0.7f), v3(0.75f, 6.9f, 0.7f), col(0.1f, 0.12f, 0.25f), MAT_PLAIN);
        mb_box(v3(0.4f, 6.3f, -0.7f), v3(1.3f, 6.45f, 0.7f), col(0.05f, 0.05f, 0.08f), MAT_PLAIN);
    } else {
        mb_box(v3(-0.72f, 6.1f, -0.66f), v3(0.5f, 6.75f, 0.66f), col(0.18f, 0.12f, 0.08f), MAT_PLAIN);
    }
}

static void build_leg(void) {
    mb_box(v3(-0.45f, -2.4f, -0.45f), v3(0.45f, 0, 0.45f), col(1, 1, 1), MAT_PAINT);
    mb_box(v3(-0.5f, -2.7f, -0.5f), v3(0.9f, -2.35f, 0.5f), col(0.08f, 0.07f, 0.07f), MAT_PLAIN);
}

// --- Helicopter, pickups, markers ---------------------------------------------------------------------------

static void build_heli(void) {
    Col body = col(1, 1, 1);
    mb_taper(v3(-5, 0, -3), v3(5, 6, 3), 2.5f, 1, 0.8f, body, MAT_PAINT, body, MAT_PAINT);
    mb_taper(v3(3, 0.6f, -2.6f), v3(6.5f, 5, 2.6f), 2.5f, 0, 0.6f, col(1, 1, 1), MAT_GLASS, col(1, 1, 1), MAT_GLASS);
    mb_taper(v3(-16, 2.6f, -0.8f), v3(-4, 4.4f, 0.8f), 0, 0, 0.2f, body, MAT_PAINT, body, MAT_PAINT);
    mb_box(v3(-16.5f, 2.6f, -0.3f), v3(-14, 8, 0.3f), body, MAT_PAINT);
    for(int side = -1; side <= 1; side += 2) mb_box(v3(-5, -1.6f, side * 3 - 0.3f), v3(5, -1.2f, side * 3 + 0.3f), dark(), MAT_PLAIN);
    mb_cylinder(v3(0, 6, 0), 0.6f, 0.6f, 1.2f, 6, dark(), MAT_PLAIN, true);
    mb_box(v3(4.8f, 0.4f, -0.6f), v3(5.6f, 1.2f, 0.6f), col(1, 1, 0.9f), MAT_LIGHT); // searchlight
    heli_body = mb_upload(-1);
    mb_begin();
    mb_box(v3(-17, 7.1f, -0.6f), v3(17, 7.3f, 0.6f), dark(), MAT_PLAIN);
    mb_box(v3(-0.6f, 7.1f, -17), v3(0.6f, 7.3f, 17), dark(), MAT_PLAIN);
    heli_rotor = mb_upload(-1);
}

// --- Landmarks ---------------------------------------------------------------------------------------------

// Where a landmark is: its real position from OpenStreetMap if the map generator found it,
// otherwise the game's place for it.
static bool landmark_xy(const char* name, float* x, float* z) {
    for(int i = 0; i < (int)(sizeof(LANDMARK_POS) / sizeof(LANDMARK_POS[0])); i++) {
        if(str_eq(LANDMARK_POS[i].name, name)) {
            *x = LANDMARK_POS[i].tx * TILE;
            *z = LANDMARK_POS[i].ty * TILE;
            return true;
        }
    }
    return place_xy(name, x, z);
}

// Starts a landmark mesh at the named place; the model is then built around (0, 0).
static bool at(const char* name, float* x, float* z) {
    Landmark* l = &landmarks[landmark_count];
    if(landmark_count >= MAX_LANDMARKS || !landmark_xy(name, &l->x, &l->z)) return false;
    *x = 0;
    *z = 0;
    l->scale = 1;
    mb_begin();
    return true;
}

// The city is three times the size it was when these were made.
#define LANDMARK_K 3.0f

static void landmark_done(float scale) {
    Landmark* l = &landmarks[landmark_count];
    l->scale = scale * LANDMARK_K;
    l->mesh = mb_upload(-1);
    if(l->mesh >= 0) landmark_count++;
}

static void fernsehturm(void) {
    float x, z;
    if(!at("Fernsehturm", &x, &z)) return;
    Col concrete = col(0.84f, 0.84f, 0.82f);
    mb_box(v3(x - 24, 0, z - 24), v3(x + 24, 12, z + 24), col(0.7f, 0.7f, 0.68f), MAT_FACADE);
    mb_cylinder(v3(x, 12, z), 10, 6, 300, 12, concrete, MAT_CONCRETE, false);
    mb_sphere(v3(x, 340, z), 26, 8, 16, col(0.78f, 0.8f, 0.84f), MAT_PLAIN);
    mb_cylinder(v3(x, 333, z), 26.6f, 26.6f, 7, 16, col(1, 1, 1), MAT_GLASS, false);
    mb_cylinder(v3(x, 364, z), 4, 3, 20, 8, concrete, MAT_CONCRETE, false);
    for(int i = 0; i < 6; i++) {
        mb_cylinder(v3(x, 384 + i * 34, z), 2.8f - i * 0.35f, 2.5f - i * 0.35f, 34, 6, i % 2 ? col(0.9f, 0.9f, 0.9f) : col(0.8f, 0.15f, 0.12f), MAT_PLAIN, false);
    }
    mb_box(v3(x - 1.2f, 588, z - 1.2f), v3(x + 1.2f, 590.5f, z + 1.2f), col(1, 0.1f, 0.05f), MAT_LIGHT);
    landmark_done(1); // 368 m at 1.6 units per metre
}

static void brandenburger_tor(void) {
    float x, z;
    if(!at("Brandenburger Tor", &x, &z)) return;
    Col stone = col(0.86f, 0.80f, 0.64f);
    for(int i = 0; i < 6; i++) {
        float cz = z - 62 + i * 24.8f;
        for(int row = -1; row <= 1; row += 2) mb_cylinder(v3(x + row * 6, 0.6f, cz), 2.6f, 2.3f, 44, 8, stone, MAT_CONCRETE, false);
    }
    // Walls between the outer passages.
    for(int side = -1; side <= 1; side += 2) mb_box(v3(x - 7, 0, z + side * 50 - 2), v3(x + 7, 44, z + side * 50 + 2), stone, MAT_CONCRETE);
    mb_box(v3(x - 9, 44, z - 66), v3(x + 9, 56, z + 66), stone, MAT_CONCRETE);
    mb_box(v3(x - 9.5f, 52, z - 66.5f), v3(x + 9.5f, 53, z + 66.5f), col(0.7f, 0.64f, 0.5f), MAT_PLAIN);
    mb_taper(v3(x - 8, 56, z - 30), v3(x + 8, 63, z + 30), 1, 1, 4, stone, MAT_CONCRETE, stone, MAT_CONCRETE);
    // The Quadriga on top.
    Col bronze = col(0.3f, 0.46f, 0.40f);
    mb_box(v3(x - 5, 63, z - 6), v3(x + 4, 66, z + 6), bronze, MAT_PLAIN);
    for(int i = 0; i < 4; i++) mb_box(v3(x + 1, 66, z - 5.5f + i * 3), v3(x + 6, 70, z - 4 + i * 3), bronze, MAT_PLAIN);
    mb_box(v3(x - 3, 66, z - 1), v3(x - 1, 75, z + 1), bronze, MAT_PLAIN);
    landmark_done(0.56f);
}

static void siegessaeule(void) {
    float x, z;
    if(!at("Siegessaeule", &x, &z)) return;
    mb_cylinder(v3(x, 0, z), 18, 16, 8, 12, col(0.55f, 0.36f, 0.30f), MAT_CONCRETE, true);
    mb_cylinder(v3(x, 8, z), 12, 12, 22, 12, col(0.55f, 0.36f, 0.30f), MAT_CONCRETE, true);
    mb_cylinder(v3(x, 30, z), 6.5f, 5.5f, 150, 10, col(0.82f, 0.74f, 0.58f), MAT_CONCRETE, false);
    Col gold = col(0.95f, 0.72f, 0.22f);
    mb_cylinder(v3(x, 180, z), 3, 2.5f, 12, 8, gold, MAT_PLAIN, true);
    mb_box(v3(x - 1.5f, 186, z - 7), v3(x + 1.5f, 189, z + 7), gold, MAT_PLAIN); // wings
    mb_sphere(v3(x, 194, z), 2, 3, 6, gold, MAT_PLAIN);
    landmark_done(0.55f);
}

static void funkturm(void) {
    float x, z;
    if(!at("Funkturm", &x, &z)) return;
    Col steel = col(0.62f, 0.32f, 0.22f);
    for(int i = 0; i < 4; i++) {
        float a = PI / 4 + i * PI / 2;
        mb_taper(v3(x + m_cos(a) * 18 - 1, 0, z + m_sin(a) * 18 - 1), v3(x + m_cos(a) * 18 + 1, 60, z + m_sin(a) * 18 + 1), 0, 0, 0, steel, MAT_PLAIN, steel, MAT_PLAIN);
    }
    mb_cylinder(v3(x, 0, z), 18, 3, 420, 4, steel, MAT_PLAIN, false);
    mb_box(v3(x - 9, 160, z - 9), v3(x + 9, 172, z + 9), col(0.85f, 0.85f, 0.8f), MAT_FACADE);
    mb_box(v3(x - 0.8f, 420, z - 0.8f), v3(x + 0.8f, 422, z + 0.8f), col(1, 0.1f, 0.05f), MAT_LIGHT);
    landmark_done(0.56f);
}

static void gedaechtniskirche(void) {
    float x, z;
    if(!at("Gedaechtniskirche", &x, &z)) return;
    Col stone = col(0.38f, 0.33f, 0.30f);
    mb_box(v3(x - 14, 0, z - 14), v3(x + 14, 120, z + 14), stone, MAT_CONCRETE);
    // The broken top.
    mb_box(v3(x - 14, 120, z - 14), v3(x + 4, 136, z + 2), stone, MAT_CONCRETE);
    mb_box(v3(x - 14, 136, z - 14), v3(x - 6, 146, z - 4), stone, MAT_CONCRETE);
    // The new octagonal church beside it: blue glass.
    mb_cylinder(v3(x - 45, 0, z), 18, 18, 40, 8, col(0.2f, 0.3f, 0.7f), MAT_LIGHT, true);
    landmark_done(0.8f);
}

static void reichstag(void) {
    float x, z;
    if(!landmark_xy("Reichstag", &x, &z)) return;
    // The glass dome sits on the highest roof nearby.
    int tx = (int)x / TILE, ty = (int)z / TILE;
    float best = 0;
    int bx = tx, by = ty;
    for(int dy = -4; dy <= 4; dy++) {
        for(int dx = -4; dx <= 4; dx++) {
            float h = roof_height(tx + dx, ty + dy);
            if(h > best) {
                best = h;
                bx = tx + dx;
                by = ty + dy;
            }
        }
    }
    if(best <= 0) return;
    Landmark* l = &landmarks[landmark_count];
    if(landmark_count >= MAX_LANDMARKS) return;
    l->x = bx * TILE + TILE / 2.0f;
    l->z = by * TILE + TILE / 2.0f;
    mb_begin();
    float cx = 0, cz = 0;
    mb_cylinder(v3(cx, best, cz), 48, 48, 12, 12, col(0.8f, 0.78f, 0.72f), MAT_CONCRETE, true);
    mb_sphere(v3(cx, best + 12, cz), 45, 6, 12, col(1, 1, 1), MAT_GLASS);
    landmark_done(1 / LANDMARK_K); // already at full size
}

// --- Setup and drawing -------------------------------------------------------------------------------------

void models_init(void) {
    for(int m = 0; m < GTF_CAR_MODEL_COUNT; m++) {
        mb_begin();
        int kind = gtf_car_models[m].kind;
        if(kind == GTF_KIND_BIKE) build_bike();
        else if(kind == GTF_KIND_BOAT) build_boat(m);
        else build_car(m, false);
        car_mesh[m] = mb_upload(-1);
    }
    mb_begin();
    build_car(GTF_MODEL_TEMPELHOF_RS, true);
    police_mesh = mb_upload(-1);
    mb_begin();
    mb_box(v3(-0.8f, 0, -2.4f), v3(0.8f, 0.7f, 0), col(1, 1, 1), MAT_LIGHT);
    lightbar_mesh = mb_upload(-1);
    mb_begin();
    build_tank();
    for(int i = 0; i < 5; i++) {
        mb_begin();
        build_upper(SKINS[i % 4], i == 4 ? 1 : 0);
        ped_upper[i] = mb_upload(-1);
    }
    mb_begin();
    build_leg();
    ped_leg = mb_upload(-1);
    mb_begin();
    build_heli();
    mb_begin();
    mb_box(v3(-1.5f, -1.5f, -1.5f), v3(1.5f, 1.5f, 1.5f), col(1, 1, 1), MAT_LIGHT);
    cube_mesh = mb_upload(-1);
    mb_begin();
    mb_cylinder(v3(0, 0, 0), 1, 1, 1, 20, col(1, 1, 1), MAT_LIGHT, false);
    ring_mesh = mb_upload(-1);
    fernsehturm();
    brandenburger_tor();
    siegessaeule();
    funkturm();
    gedaechtniskirche();
    reichstag();
}

static void draw(int mesh, M4 m, Col tint, int mode) {
    float t[4] = {tint.r, tint.g, tint.b, tint.a};
    gpu_draw(mesh, m.m, t, mode);
}

void draw_landmarks(V3 eye) {
    for(int i = 0; i < landmark_count; i++) {
        const Landmark* l = &landmarks[i];
        float dx = l->x - eye.x, dz = l->z - eye.z;
        if(dx * dx + dz * dz > 16000.0f * 16000.0f) continue;
        draw(l->mesh, m_place(l->x, 0, l->z, 0, l->scale, l->scale, l->scale), col(1, 1, 1), DRAW_OPAQUE);
    }
}

void draw_car3d(int i, float y) {
    const Car* c = &G.cars[i];
    Col paint = c->police ? col(0.93f, 0.94f, 0.96f) : CAR_PAINT[c->color % 12];
    if(c->health <= 0) paint = col(0.12f, 0.11f, 0.1f);
    // A little body roll in corners and dip when braking, from the sideways and forward speed.
    float ca = m_cos(c->a), sa = m_sin(c->a);
    float side = -c->vx * sa + c->vy * ca;
    float roll = m_clamp(side * 0.002f, -0.08f, 0.08f);
    M4 base = m_place(c->x, y, c->y, c->a, 1, 1, 1);
    if(c->tank) {
        draw(tank_hull, base, col(1, 1, 1), DRAW_OPAQUE);
        float ta = m_atan2(G.p.y - c->y, G.p.x - c->x);
        draw(tank_turret, m_place(c->x, y, c->y, ta, 1, 1, 1), col(1, 1, 1), DRAW_OPAQUE);
        return;
    }
    M4 rollm = m_identity();
    float cr = m_cos(roll), sr = m_sin(roll);
    rollm.m[5] = cr;
    rollm.m[6] = sr;
    rollm.m[9] = -sr;
    rollm.m[10] = cr;
    M4 m = m_mul(base, rollm);
    int mesh = c->police ? police_mesh : car_mesh[c->model];
    draw(mesh, m, paint, DRAW_OPAQUE);
    if(c->police) {
        bool on = c->driver == DRIVER_COP && G.p.wanted > 0;
        bool flip = ((int)(G.time * 8) & 1);
        Col red = on ? (flip ? col(1, 0.1f, 0.1f) : col(0.3f, 0.02f, 0.02f)) : col(0.4f, 0.1f, 0.1f);
        Col blue = on ? (!flip ? col(0.2f, 0.4f, 1) : col(0.02f, 0.05f, 0.3f)) : col(0.1f, 0.15f, 0.4f);
        Shape s = shape_of(c->model);
        float top = s.ground + s.body + s.cabin;
        draw(lightbar_mesh, m_mul(m, m_translate(-1.2f, top, 0)), blue, DRAW_OPAQUE);
        draw(lightbar_mesh, m_mul(m, m_mul(m_translate(-1.2f, top, 0), m_place(0, 0, 0, PI, 1, 1, 1))), red, DRAW_OPAQUE);
    }
    // A rider on a bike.
    if(gtf_car_models[c->model].kind == GTF_KIND_BIKE && c->driver != DRIVER_NONE) {
        bool player = i == G.p.car;
        Col shirt = player ? col(0.95f, 0.75f, 0.12f) : CAR_PAINT[(c->color + 5) % 12];
        draw(ped_upper[player ? 1 : c->color % 4], m_mul(m, m_translate(-1.2f, 0.4f, 0)), shirt, DRAW_OPAQUE);
    }
}

void draw_ped3d(float x, float y, float z, float a, float anim, Col shirt, Col pants, int look, bool dead, bool cop) {
    int upper = cop ? ped_upper[4] : ped_upper[look & 3];
    if(dead) {
        M4 m = m_mul(m_place(x, y + 0.7f, z, a, 1, 1, 1), m_pitch(-PI / 2));
        draw(upper, m, shirt, DRAW_OPAQUE);
        draw(ped_leg, m_mul(m, m_translate(0, 2.7f, -0.55f)), pants, DRAW_OPAQUE);
        draw(ped_leg, m_mul(m, m_translate(0, 2.7f, 0.55f)), pants, DRAW_OPAQUE);
        return;
    }
    M4 base = m_place(x, y, z, a, 1, 1, 1);
    float swing = m_sin(anim * 10) * 0.6f;
    draw(upper, m_mul(base, m_translate(0, m_abs(m_sin(anim * 10)) * 0.15f, 0)), shirt, DRAW_OPAQUE);
    draw(ped_leg, m_mul(base, m_mul(m_translate(0, 2.7f, -0.55f), m_pitch(swing))), pants, DRAW_OPAQUE);
    draw(ped_leg, m_mul(base, m_mul(m_translate(0, 2.7f, 0.55f), m_pitch(-swing))), pants, DRAW_OPAQUE);
}

void draw_heli3d(float x, float y, float z, float a, float rotor) {
    M4 m = m_mul(m_place(x, y, z, a, 1, 1, 1), m_pitch(-0.12f));
    draw(heli_body, m, col(0.15f, 0.22f, 0.5f), DRAW_OPAQUE);
    draw(heli_rotor, m_mul(m, m_place(0, 0, 0, rotor, 1, 1, 1)), col(1, 1, 1), DRAW_OPAQUE);
}

void draw_pickup3d(int type, float x, float y, float z, float t) {
    Col c = type == PU_WEAPON ? col(1, 0.78f, 0.25f) : type == PU_HEALTH ? col(1, 0.25f, 0.25f) : type == PU_ARMOR ? col(0.3f, 0.55f, 1) : col(1, 0.9f, 0.3f);
    M4 m = m_place(x, y + 4 + m_sin(t * 3) * 0.8f, z, t * 1.5f, 1, 1, 1);
    draw(cube_mesh, m, c, DRAW_OPAQUE);
}

void draw_marker3d(float x, float y, float z, float radius, float height, Col c) {
    draw(ring_mesh, m_place(x, y, z, 0, radius, height, radius), c, DRAW_BLEND);
}
