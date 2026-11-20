#include "gtf_music.h"

#include <furi.h>
#include <furi_hal.h>

#define GAP_MS 30
#define SLIDE_MS 120
#define KICK_MS 45
#define VIB_PERIOD_MS 160
#define VOLUME 0.55f
#define R 0 // rest

#define FX_VIB 1 // vibrato on the lead
#define FX_LEG 2 // no gap before the next note
#define FX_KICK 4 // pitch dive at the start: the drum hit

typedef struct {
    uint16_t freq;
    uint8_t units;
    uint16_t from; // glide up or down from this pitch at the start of the note
    uint8_t fx;
} Note;

// "Spree Nights", composed by tools/gen_theme.py.
#include "gtf_theme.h"

#define THEME_LEN (sizeof(THEME) / sizeof(THEME[0]))

static bool playing;
static uint32_t start_ms;
static float last_freq;

uint32_t gtf_music_length_ms(void) {
    uint32_t units = 0;
    for(size_t i = 0; i < THEME_LEN; i++) units += THEME[i].units;
    return units * UNIT_MS;
}

uint32_t gtf_music_bar_ms(void) {
    return BAR_MS;
}

bool gtf_music_playing(void) {
    return playing;
}

void gtf_music_start(void) {
    if(playing || furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)) return;
    if(!furi_hal_speaker_acquire(100)) return;
    playing = true;
    start_ms = furi_get_tick();
    last_freq = -1;
}

static float note_freq(const Note* n, uint32_t t) {
    float f = n->freq;
    if(n->from && t < SLIDE_MS) f = n->from + (f - n->from) * (float)t / SLIDE_MS;
    if((n->fx & FX_KICK) && t < KICK_MS) f *= 1.0f + 1.5f * (1.0f - (float)t / KICK_MS);
    if((n->fx & FX_VIB) && t > SLIDE_MS) {
        // Triangle-wave wobble of about 1.5%.
        uint32_t ph = t % VIB_PERIOD_MS;
        float tri = ph < VIB_PERIOD_MS / 2 ? (float)ph / (VIB_PERIOD_MS / 2) : 2.0f - (float)ph / (VIB_PERIOD_MS / 2);
        f *= 1.0f + 0.015f * (tri * 2.0f - 1.0f);
    }
    return f;
}

void gtf_music_update(void) {
    if(!playing) return;
    uint32_t t = (furi_get_tick() - start_ms) % gtf_music_length_ms();

    size_t index = 0;
    uint32_t note_start = 0;
    while(index < THEME_LEN - 1 && t >= note_start + THEME[index].units * UNIT_MS) {
        note_start += THEME[index].units * UNIT_MS;
        index++;
    }
    const Note* n = &THEME[index];
    uint32_t in_note = t - note_start;
    uint32_t len = n->units * UNIT_MS;
    bool on = n->freq != R && ((n->fx & FX_LEG) || in_note < len - GAP_MS);

    float f = on ? note_freq(n, in_note) : 0;
    // Round so repeated updates of a steady note don't retrigger the speaker.
    f = (float)(int)(f + 0.5f);
    if(f == last_freq) return;
    if(f > 0) {
        furi_hal_speaker_start(f, VOLUME);
    } else {
        furi_hal_speaker_stop();
    }
    last_freq = f;
}

void gtf_music_stop(void) {
    if(!playing) return;
    furi_hal_speaker_stop();
    if(furi_hal_speaker_is_mine()) furi_hal_speaker_release();
    playing = false;
}
