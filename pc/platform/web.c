// The browser: JavaScript in web/shell.html calls these exports and provides plat_save/plat_load.
#include "../src/game.h"

#define AUDIO_MAX 8192
static int16_t audio_buf[AUDIO_MAX];

__attribute__((export_name("web_audio_buf"))) int16_t* web_audio_buf(void) {
    return audio_buf;
}

__attribute__((export_name("web_init"))) void web_init(uint32_t seed) {
    game_init(seed);
}

__attribute__((export_name("web_frame"))) void web_frame(float dt, uint32_t keys) {
    game_frame(dt, keys);
}

__attribute__((export_name("web_pixels"))) const uint32_t* web_pixels(void) {
    return game_pixels();
}

__attribute__((export_name("web_audio"))) void web_audio(int frames, int rate) {
    game_audio(audio_buf, frames > AUDIO_MAX ? AUDIO_MAX : frames, rate);
}

__attribute__((export_name("web_save"))) void web_save(void) {
    save_game();
}
