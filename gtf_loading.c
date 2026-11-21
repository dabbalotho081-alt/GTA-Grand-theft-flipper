#include "gtf_loading.h"
#include "gtf_map.h"
#include "gtf_music.h"
#include "gtf_slides.h"

#include <storage/storage.h>

#define PIX_PATH APP_ASSETS_PATH("loading.gtfpix")
#define FLASH_MS 90 // white flash on each cut
#define LOGO_DROP_MS 350
#define CAPTION_SLIDE_MS 250
#define VIEW_BYTES (SCREEN_W * SCREEN_H / 8)
#define SKIP_HINT_MS 2500

// Two slides in RAM: the one on screen and the next one, read ahead from the SD card.
static uint8_t* slide_buf[2];
static int8_t slide_in[2];
static uint8_t* view;
static bool pix_ok;

static bool read_slide(int slide, uint8_t* dst) {
    const GTFSlide* s = &gtf_slides[slide];
    size_t bytes = (size_t)s->w * s->h / 8;
    bool ok = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, PIX_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        ok = storage_file_seek(file, s->offset, true) && storage_file_read(file, dst, bytes) == bytes;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static uint32_t slide_start_ms(int slide) {
    uint32_t bars = 0;
    for(int i = 0; i < slide; i++) bars += gtf_slides[i].bars;
    return bars * gtf_music_bar_ms();
}

static int slide_at(uint32_t ms) {
    int i = 0;
    while(i < GTF_SLIDE_COUNT - 1 && ms >= slide_start_ms(i + 1)) i++;
    return i;
}

static void ensure_loaded(int slide) {
    if(!pix_ok || slide >= GTF_SLIDE_COUNT) return;
    int slot = slide % 2;
    if(slide_in[slot] == slide) return;
    if(read_slide(slide, slide_buf[slot])) {
        slide_in[slot] = (int8_t)slide;
    } else {
        pix_ok = false;
    }
}

void gtf_loading_begin(GTFGame* game) {
    slide_buf[0] = malloc(GTF_SLIDE_MAX_BYTES);
    slide_buf[1] = malloc(GTF_SLIDE_MAX_BYTES);
    view = malloc(VIEW_BYTES);
    slide_in[0] = slide_in[1] = -1;
    pix_ok = true;
    ensure_loaded(0);
    ensure_loaded(1);

    if(game->settings.music) gtf_music_start();
    game->loading_start = furi_get_tick();
    game->loading_ms = gtf_music_length_ms();
    game->skip_held = false;
}

void gtf_loading_end(GTFGame* game) {
    gtf_music_stop();
    for(int i = 0; i < 2; i++) {
        free(slide_buf[i]);
        slide_buf[i] = NULL;
        slide_in[i] = -1;
    }
    free(view);
    view = NULL;
    game->skip_held = false;
    game->state = GameStateTitle;
}

void gtf_loading_tick(GTFGame* game) {
    // Warm up the chunks around the start while the slideshow runs.
    if(++game->loading_ticks == 2) gtf_map_focus(GTF_START_TX * TILE_SIZE, GTF_START_TY * TILE_SIZE);
    gtf_music_update();

    uint32_t now = furi_get_tick();
    int slide = slide_at(now - game->loading_start);
    ensure_loaded(slide);
    ensure_loaded(slide + 1);

    if(now - game->loading_start >= game->loading_ms ||
       (game->skip_held && now - game->skip_since >= SKIP_HOLD_MS)) {
        gtf_loading_end(game);
    }
}

void gtf_loading_input(GTFGame* game, InputEvent* input) {
    if(input->key == InputKeyDown) {
        if(input->type == InputTypePress) {
            game->skip_held = true;
            game->skip_since = furi_get_tick();
        } else if(input->type == InputTypeRelease) {
            // Let go too soon: say how skipping works, so a tap doesn't look like it did nothing.
            if(game->skip_held) game->skip_hint_until = furi_get_tick() + SKIP_HINT_MS;
            game->skip_held = false;
        }
    } else if(input->key == InputKeyBack && input->type == InputTypeShort) {
        game->running = false;
    } else if(input->type == InputTypePress) {
        game->skip_hint_until = furi_get_tick() + SKIP_HINT_MS;
    }
}

// Copies the 128x64 window at (x, y) out of a slide into the view buffer.
static void crop(const uint8_t* src, int w, int x, int y) {
    int row_bytes = w / 8;
    int shift = x % 8;
    for(int j = 0; j < SCREEN_H; j++) {
        const uint8_t* s = src + (y + j) * row_bytes + x / 8;
        uint8_t* d = view + j * (SCREEN_W / 8);
        int left = row_bytes - x / 8; // bytes available to the right of the window start
        for(int i = 0; i < SCREEN_W / 8; i++) {
            uint8_t lo = s[i];
            uint8_t hi = i + 1 < left ? s[i + 1] : 0;
            d[i] = shift ? (uint8_t)((lo >> shift) | (hi << (8 - shift))) : lo;
        }
    }
}

static int lerp(int a, int b, uint32_t t, uint32_t len) {
    return a + (int)((int64_t)(b - a) * (int64_t)t / (int64_t)len);
}

static void draw_logo(Canvas* canvas, uint32_t t, int y) {
    // The logo drops in, then BERLIN spells itself out one letter per beat.
    int x = (SCREEN_W - GTF_LOGO_W) / 2;
    if(t < LOGO_DROP_MS) {
        uint32_t k = LOGO_DROP_MS - t;
        y -= (int)(k * k * (GTF_LOGO_H + y) / (LOGO_DROP_MS * LOGO_DROP_MS));
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_xbm(canvas, x, y, GTF_LOGO_W, GTF_LOGO_H, gtf_logo_mask);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_xbm(canvas, x, y, GTF_LOGO_W, GTF_LOGO_H, gtf_logo_fill);

    static const char WORD[] = "BERLIN";
    uint32_t beat = gtf_music_bar_ms() / 4;
    int letters = t < LOGO_DROP_MS ? 0 : (int)((t - LOGO_DROP_MS) / (beat / 2)) + 1;
    if(letters <= 0) return;
    if(letters > 6) letters = 6;
    int by = y + GTF_LOGO_H + 1;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 34, by, 60, 12, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    char ch[2] = {0, 0};
    for(int i = 0; i < letters; i++) {
        ch[0] = WORD[i];
        canvas_draw_str_aligned(canvas, 40 + i * 10, by + 2, AlignCenter, AlignTop, ch);
    }
}

static void draw_caption(Canvas* canvas, const GTFSlide* s, uint32_t t) {
    canvas_set_font(canvas, FontPrimary);
    int w = canvas_string_width(canvas, s->caption) + 8;
    int x = t < CAPTION_SLIDE_MS ? lerp(-w, 0, t, CAPTION_SLIDE_MS) : 0;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, x, 47, w, 17);
    canvas_draw_box(canvas, x + w, 49, 2, 15);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_line(canvas, x, 47, x + w - 1, 47);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + 3, 55, s->area);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, x + 3, 63, s->caption);
}

static void draw_skip(Canvas* canvas, GTFGame* game) {
    uint32_t now = furi_get_tick();
    if(game->skip_held) {
        uint32_t held = now - game->skip_since;
        if(held > SKIP_HOLD_MS) held = SKIP_HOLD_MS;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 78, 0, 50, 12, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 78, 0, 50, 12, 2);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 81, 8, "Skip");
        canvas_draw_frame(canvas, 100, 3, 25, 6);
        canvas_draw_box(canvas, 101, 4, (int)(held * 23 / SKIP_HOLD_MS), 4);
    } else if(now < game->skip_hint_until) {
        // After a tap: spell it out in the middle of the screen.
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, 14, 18, 100, 28, 3);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rframe(canvas, 15, 19, 98, 26, 2);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 21, AlignCenter, AlignTop, "Hold DOWN for");
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignTop, "3 sec to skip");
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 62, 0, 66, 11, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rframe(canvas, 62, 0, 66, 11, 2);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 65, 8, "Hold Down: skip");
    }
}

void gtf_loading_draw(Canvas* canvas, GTFGame* game) {
    uint32_t elapsed = furi_get_tick() - game->loading_start;
    if(elapsed > game->loading_ms) elapsed = game->loading_ms;
    int slide = slide_at(elapsed);
    const GTFSlide* s = &gtf_slides[slide];
    uint32_t start = slide_start_ms(slide);
    uint32_t len = s->bars * gtf_music_bar_ms();
    uint32_t t = elapsed - start;
    if(t > len) t = len;

    int slot = slide % 2;
    if(view && slide_in[slot] == slide) {
        crop(slide_buf[slot], s->w, lerp(s->x0, s->x1, t, len), lerp(s->y0, s->y1, t, len));
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_xbm(canvas, 0, 0, SCREEN_W, SCREEN_H, view);
    } else {
        // No photos on the SD card: a plain black backdrop.
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 0, SCREEN_W, SCREEN_H);
    }
    if(slide > 0 && t < FLASH_MS) {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 0, 0, SCREEN_W, SCREEN_H);
        return;
    }

    if(slide == 0 || slide == GTF_SLIDE_COUNT - 1) {
        draw_logo(canvas, t, 12);
    } else {
        draw_caption(canvas, s, t);
    }
    draw_skip(canvas, game);
}
