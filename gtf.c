#include "gtf.h"
#include "gtf_map.h"
#include "gtf_story.h"
#include "gtf_music.h"
#include "gtf_property.h"
#include "gtf_extras.h"
#include "gtf_loading.h"

#define GTF_TICK_MS 50
#define GTF_MUSIC_MS 10

#define GTF_DRAW_WAIT_MS 200

// Drawing and input both run on the Flipper's GUI thread. Neither may wait forever on the
// game: if the game thread ever stalled, that would freeze the whole Flipper with it.
static void gtf_draw_callback(Canvas* canvas, void* ctx) {
    GTFGame* game = ctx;
    if(furi_mutex_acquire(game->mutex, GTF_DRAW_WAIT_MS) != FuriStatusOk) {
        // The game thread is stuck on something: say so instead of hanging the GUI.
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignCenter, "GTF is busy...");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignCenter, "Please report this screen");
        return;
    }
    gtf_game_draw(game, canvas);
    furi_mutex_release(game->mutex);
}

static void gtf_input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* event_queue = ctx;
    // If the queue is full the game is behind; dropping a press beats blocking the GUI.
    furi_message_queue_put(event_queue, input_event, 0);
}

int32_t gtf_app(void* p) {
    UNUSED(p);

    GTFGame* game = malloc(sizeof(GTFGame));
    game->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    gtf_game_init(game);
    if(!gtf_map_open()) game->state = GameStateNoMap;
    gtf_story_load(game);
    gtf_property_load(game);
    gtf_extras_open();
    gtf_extras_load(game);
    if(game->state == GameStateLoading) {
        if(game->settings.intro) {
            gtf_loading_begin(game);
        } else {
            game->state = GameStateTitle; // intro switched off in Settings
        }
    }

    FuriMessageQueue* event_queue = furi_message_queue_alloc(16, sizeof(InputEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, gtf_draw_callback, game);
    view_port_input_callback_set(view_port, gtf_input_callback, event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    // The game ticks at a steady 20 per second. Button presses are handled (and shown) straight
    // away but don't add extra ticks, so the game doesn't speed up and slow down as you press.
    InputEvent event;
    uint32_t next_tick = furi_get_tick() + GTF_TICK_MS;
    while(game->running) {
        int32_t until = (int32_t)(next_tick - furi_get_tick());
        uint32_t wait = until > 0 ? (uint32_t)until : 0;
        // The music needs finer timing than the game for its slides and vibrato.
        if(gtf_music_playing() && wait > GTF_MUSIC_MS) wait = GTF_MUSIC_MS;
        FuriStatus status = furi_message_queue_get(event_queue, &event, wait);

        furi_mutex_acquire(game->mutex, FuriWaitForever);
        bool redraw = false;
        if(status == FuriStatusOk) {
            gtf_game_handle_input(game, &event);
            redraw = true;
        }
        gtf_music_update();
        int32_t late = (int32_t)(furi_get_tick() - next_tick);
        if(late >= 0) {
            gtf_game_tick(game);
            // Catch up by at most a couple of ticks; after a long stall, just carry on.
            next_tick = late > 2 * GTF_TICK_MS ? furi_get_tick() + GTF_TICK_MS : next_tick + GTF_TICK_MS;
            redraw = true;
        }
        furi_mutex_release(game->mutex);

        if(redraw) view_port_update(view_port);
    }

    if(game->state == GameStateLoading) gtf_loading_end(game);
    gtf_music_stop();
    if(game->state != GameStateNoMap) gtf_extras_save(game);
    gtf_extras_close();
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_message_queue_free(event_queue);
    furi_record_close(RECORD_GUI);
    gtf_map_close();
    furi_mutex_free(game->mutex);
    free(game);

    return 0;
}
