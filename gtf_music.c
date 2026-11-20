#include "gtf_music.h"

#include <furi.h>
#include <furi_hal.h>

// 92 BPM on a triplet grid: 12 units per beat, so 8+4 is a swung eighth pair.
#define UNIT_MS 54
#define GAP_MS 30
#define SLIDE_MS 120
#define VIB_PERIOD_MS 160
#define VOLUME 0.55f

// Note frequencies in Hz.
#define EB3 156
#define G3 196
#define BB3 233
#define C4 262
#define D4 294
#define EB4 311
#define F4 349
#define FS4 370
#define A4 440
#define BB4 466
#define C5 523
#define D5 587
#define EB5 622
#define F5 698
#define G5 784
#define R 0

#define FX_VIB 1 // vibrato, for the whistle lead
#define FX_LEG 2 // no gap before the next note

typedef struct {
    uint16_t freq;
    uint8_t units;
    uint16_t from; // glide up or down from this pitch at the start of the note
    uint8_t fx;
} Note;

// Original G-funk style theme: a swung bass riff answered by a sliding whistle lead,
// over Gm - Eb - Cm - D.
static const Note THEME[] = {
    // Gm
    {G3, 8, 0, 0}, {G3, 4, 0, 0}, {R, 4, 0, 0}, {BB3, 4, 0, 0}, {C4, 4, 0, 0},
    {F5, 8, D5, FX_VIB | FX_LEG}, {D5, 4, 0, 0}, {F5, 4, 0, 0}, {G5, 8, F5, FX_VIB},
    // Eb
    {EB3, 8, 0, 0}, {EB3, 4, 0, 0}, {R, 4, 0, 0}, {G3, 4, 0, 0}, {BB3, 4, 0, 0},
    {G5, 4, 0, FX_LEG}, {F5, 4, 0, 0}, {D5, 8, 0, FX_VIB | FX_LEG}, {C5, 8, D5, FX_VIB},
    // Cm
    {C4, 8, 0, 0}, {C4, 4, 0, 0}, {R, 4, 0, 0}, {EB4, 4, 0, 0}, {F4, 4, 0, 0},
    {EB5, 8, C5, FX_VIB}, {D5, 4, 0, 0}, {C5, 4, 0, 0}, {BB4, 8, 0, FX_VIB},
    // D
    {D4, 8, 0, 0}, {D4, 4, 0, 0}, {R, 4, 0, 0}, {FS4, 4, 0, 0}, {A4, 4, 0, 0},
    {A4, 4, 0, 0}, {C5, 4, 0, FX_LEG}, {D5, 16, A4, FX_VIB},
};

#define THEME_LEN (sizeof(THEME) / sizeof(THEME[0]))

static bool playing;
static uint32_t start_ms;
static float last_freq;

uint32_t gtf_music_length_ms(void) {
    uint32_t units = 0;
    for(size_t i = 0; i < THEME_LEN; i++) units += THEME[i].units;
    return units * UNIT_MS;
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
