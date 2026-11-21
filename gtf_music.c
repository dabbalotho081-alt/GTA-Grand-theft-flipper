#include "gtf_music.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdlib.h>
#include <storage/storage.h>

#define MUSIC_PATH APP_ASSETS_PATH("music.gtfsong")
#define MUSIC_HEADER 4
#define GAP_MS 30
#define SHORT_MS 28
#define SLIDE_MS 120
#define KICK_MS 45
#define VIB_PERIOD_MS 160
#define THEME_VOLUME 0.55f
#define RADIO_VOLUME 0.45f

#define FX_VIB 1 // vibrato on the lead
#define FX_LEG 2 // no gap before the next note
#define FX_KICK 4 // pitch dive at the start: the drum hit
#define FX_SHORT 8 // a short blip: hi-hats and muted strings
// The high nibble of fx, if set, is a slide: the note glides in from (nibble - 8) semitones away.

typedef struct {
    uint8_t note; // MIDI note number, 0 for a rest
    uint8_t units;
    uint8_t fx;
} Note;

typedef struct {
    const char* artist;
    const char* title;
    uint16_t offset; // first note in files/music.gtfsong
    uint16_t count;
    uint8_t unit_ms;
    uint32_t length_ms;
} Song;

typedef struct {
    const char* name;
    const char* genre;
    uint8_t first; // into PLAYLIST
    uint8_t count;
    uint32_t length_ms;
} Station;

// The song list, composed by tools/gen_music.py. The notes are on the SD card.
#include "gtf_songs.h"

// The notes of the song that's playing: the only music in RAM.
static Note* notes;
static int8_t notes_song = -1;
static bool music_missing; // the song file couldn't be read: stay quiet, don't keep trying

static bool load_song(int song) {
    if(notes_song == song) return true;
    if(!notes) notes = malloc(MAX_SONG_NOTES * sizeof(Note));
    const Song* s = &SONGS[song];
    size_t bytes = s->count * sizeof(Note);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, MUSIC_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_seek(file, MUSIC_HEADER + s->offset * sizeof(Note), true) &&
              storage_file_read(file, notes, bytes) == bytes;
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    notes_song = ok ? (int8_t)song : -1;
    if(!ok) music_missing = true;
    return ok;
}

static void free_song(void) {
    free(notes);
    notes = NULL;
    notes_song = -1;
}

// Equal temperament from a table of one octave, so the app doesn't need powf.
static const float OCTAVE4[12] = {
    261.63f, 277.18f, 293.66f, 311.13f, 329.63f, 349.23f, 369.99f, 392.00f, 415.30f, 440.00f, 466.16f, 493.88f};

static float midi_hz(int note) {
    int octave = note / 12 - 5;
    float f = OCTAVE4[note % 12];
    return octave >= 0 ? f * (float)(1 << octave) : f / (float)(1 << -octave);
}

static bool playing;
static int8_t station = -1; // -1 while the loading theme plays
static uint32_t start_ms;
static float last_freq;
static float volume;

static bool speaker_on(void) {
    if(playing) return true;
    if(music_missing || furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)) return false;
    if(!furi_hal_speaker_acquire(100)) return false;
    playing = true;
    last_freq = -1;
    return true;
}

uint32_t gtf_music_length_ms(void) {
    return SONGS[THEME_SONG].length_ms;
}

uint32_t gtf_music_bar_ms(void) {
    return SONGS[THEME_SONG].unit_ms * 16;
}

bool gtf_music_playing(void) {
    return playing;
}

void gtf_music_start(void) {
    if(playing && station < 0) return;
    if(!speaker_on()) return;
    station = -1;
    volume = THEME_VOLUME;
    start_ms = furi_get_tick();
}

uint8_t gtf_radio_count(void) {
    return STATION_COUNT;
}

const char* gtf_radio_name(int s) {
    return STATIONS[s].name;
}

const char* gtf_radio_genre(int s) {
    return STATIONS[s].genre;
}

int gtf_radio_station(void) {
    return playing ? station : -1;
}

// The radio is "live": every station is always somewhere in its playlist, whether or not
// you're listening, so tuning back in picks up where the broadcast has got to.
static const Song* station_song(int s, uint32_t now, uint32_t* t) {
    uint32_t pos = now % STATIONS[s].length_ms;
    const Song* song = &SONGS[PLAYLIST[STATIONS[s].first]];
    for(uint8_t i = 0; i < STATIONS[s].count; i++) {
        song = &SONGS[PLAYLIST[STATIONS[s].first + i]];
        if(pos < song->length_ms) break;
        pos -= song->length_ms;
    }
    *t = pos;
    return song;
}

void gtf_radio_now_playing(int s, const char** artist, const char** title) {
    uint32_t t;
    const Song* song = station_song(s, furi_get_tick(), &t);
    *artist = song->artist;
    *title = song->title;
}

void gtf_radio_tune(int s) {
    if(s < 0) {
        if(playing && station >= 0) gtf_music_stop();
        return;
    }
    if(playing && station == s) return;
    if(!speaker_on()) return;
    station = (int8_t)s;
    volume = RADIO_VOLUME;
    last_freq = -1;
}

static float note_freq(const Note* n, uint32_t t) {
    float f = midi_hz(n->note);
    int slide = n->fx >> 4;
    if(slide && t < SLIDE_MS) {
        float from = midi_hz(n->note + slide - 8);
        f = from + (f - from) * (float)t / SLIDE_MS;
    }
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
    uint32_t t;
    const Song* song;
    if(station >= 0) {
        song = station_song(station, furi_get_tick(), &t);
    } else {
        song = &SONGS[THEME_SONG];
        t = (furi_get_tick() - start_ms) % song->length_ms;
    }

    if(!load_song(song - SONGS)) {
        gtf_music_stop();
        return;
    }
    uint16_t index = 0;
    uint32_t note_start = 0;
    while(index < song->count - 1 && t >= note_start + notes[index].units * song->unit_ms) {
        note_start += notes[index].units * song->unit_ms;
        index++;
    }
    const Note* n = &notes[index];
    uint32_t in_note = t - note_start;
    uint32_t len = n->units * song->unit_ms;
    bool on = n->note != 0 && ((n->fx & FX_LEG) || in_note + GAP_MS < len) &&
              !((n->fx & FX_SHORT) && in_note >= SHORT_MS);

    float f = on ? note_freq(n, in_note) : 0;
    // Round so repeated updates of a steady note don't retrigger the speaker.
    f = (float)(int)(f + 0.5f);
    if(f == last_freq) return;
    if(f > 0) {
        furi_hal_speaker_start(f, volume);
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
    station = -1;
    free_song();
}
