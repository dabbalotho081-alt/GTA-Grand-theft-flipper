#include "gtf.h"
#include "gtf_map.h"
#include "gtf_story.h"
#include "gtf_music.h"

#define GTF_TICK_MS 50

static void gtf_draw_callback(Canvas* canvas, void* ctx) {
    GTFGame* game = ctx;
    furi_mutex_acquire(game->mutex, FuriWaitForever);
    gtf_game_draw(game, canvas);
    furi_mutex_release(game->mutex);
}

static void gtf_input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* event_queue = ctx;
    furi_message_queue_put(event_queue, input_event, FuriWaitForever);
}

int32_t gtf_app(void* p) {
    UNUSED(p);

    GTFGame* game = malloc(sizeof(GTFGame));
    game->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    gtf_game_init(game);
    if(!gtf_map_open()) game->state = GameStateNoMap;
    gtf_story_load(game);
    if(game->state == GameStateLoading) gtf_loading_begin(game);

    FuriMessageQueue* event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, gtf_draw_callback, game);
    view_port_input_callback_set(view_port, gtf_input_callback, event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    InputEvent event;
    while(game->running) {
        FuriStatus status = furi_message_queue_get(event_queue, &event, GTF_TICK_MS);

        furi_mutex_acquire(game->mutex, FuriWaitForever);
        if(status == FuriStatusOk) {
            gtf_game_handle_input(game, &event);
        }
        gtf_game_tick(game);
        furi_mutex_release(game->mutex);

        view_port_update(view_port);
    }

    gtf_music_stop();
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_message_queue_free(event_queue);
    furi_record_close(RECORD_GUI);
    gtf_map_close();
    furi_mutex_free(game->mutex);
    free(game);

    return 0;
}
