#include "gtf_music.h"

#include <furi.h>
#include <furi_hal.h>

#define STEP_MS 125
#define GAP_MS 25
#define VOLUME 0.5f

// Note frequencies in Hz.
#define E3 165
#define F3 175
#define G3 196
#define A3 220
#define B3 247
#define C4 262
#define D4 294
#define E4 330
#define F4 349
#define G4 392
#define GS4 415
#define A4 440
#define B4 494
#define C5 523
#define D5 587
#define E5 659
#define R 0

typedef struct {
    uint16_t freq;
    uint8_t steps;
} Note;

// Original theme: a minor-key bass and arpeggio groove, Am - F - C - E, then a short lead.
static const Note THEME[] = {
    {A3, 2}, {E4, 2}, {A4, 2}, {E4, 2}, {C4, 2}, {E4, 2}, {A3, 2}, {G3, 2},
    {F3, 2}, {C4, 2}, {F4, 2}, {C4, 2}, {A3, 2}, {C4, 2}, {F3, 2}, {G3, 2},
    {C4, 2}, {G4, 2}, {C5, 2}, {G4, 2}, {E4, 2}, {G4, 2}, {C4, 2}, {B3, 2},
    {E3, 2}, {B3, 2}, {E4, 2}, {GS4, 2}, {B4, 2}, {GS4, 2}, {E4, 2}, {R, 2},
    {A4, 3}, {C5, 1}, {E5, 2}, {D5, 2}, {C5, 2}, {A4, 2}, {E4, 2}, {G4, 2},
    {A4, 6}, {R, 2}, {E4, 2}, {A3, 6},
};

#define THEME_LEN (sizeof(THEME) / sizeof(THEME[0]))

static bool playing;
static uint32_t start_ms;
static int current = -1;
static bool sounding;

uint32_t gtf_music_length_ms(void) {
    uint32_t steps = 0;
    for(size_t i = 0; i < THEME_LEN; i++) steps += THEME[i].steps;
    return steps * STEP_MS;
}

bool gtf_music_playing(void) {
    return playing;
}

void gtf_music_start(void) {
    if(playing || furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)) return;
    if(!furi_hal_speaker_acquire(100)) return;
    playing = true;
    start_ms = furi_get_tick();
    current = -1;
    sounding = false;
}

void gtf_music_update(void) {
    if(!playing) return;
    uint32_t t = (furi_get_tick() - start_ms) % gtf_music_length_ms();

    int index = 0;
    uint32_t note_start = 0;
    while(index < (int)THEME_LEN - 1 && t >= note_start + THEME[index].steps * STEP_MS) {
        note_start += THEME[index].steps * STEP_MS;
        index++;
    }
    // Cut each note a little short so repeated notes stay separate.
    bool on = THEME[index].freq != R && t < note_start + THEME[index].steps * STEP_MS - GAP_MS;

    if(index != current || on != sounding) {
        if(on) {
            furi_hal_speaker_start(THEME[index].freq, VOLUME);
        } else {
            furi_hal_speaker_stop();
        }
        current = index;
        sounding = on;
    }
}

void gtf_music_stop(void) {
    if(!playing) return;
    furi_hal_speaker_stop();
    if(furi_hal_speaker_is_mine()) furi_hal_speaker_release();
    playing = false;
    sounding = false;
}
