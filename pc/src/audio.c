// Sound: the radio stations from the Flipper version, played on a small synth, and the
// sound effects, all made up from oscillators and noise at run time.
#include "game.h"

extern const uint8_t asset_music[];
extern const uint32_t asset_music_size;

#define MUSIC_HEADER 4
#define GAP_MS 30
#define SHORT_MS 28
#define SLIDE_MS 120
#define KICK_MS 45
#define VIB_PERIOD_MS 160
#define FX_VIB 1
#define FX_LEG 2
#define FX_KICK 4
#define FX_SHORT 8

typedef struct {
    uint8_t note, units, fx;
} Note;

typedef struct {
    const char* artist;
    const char* title;
    uint16_t offset;
    uint16_t count;
    uint8_t unit_ms;
    uint32_t length_ms;
} Song;

typedef struct {
    const char* name;
    const char* genre;
    uint8_t first;
    uint8_t count;
    uint32_t length_ms;
} Station;

#include "../../gtf_songs.h"

static const Note* song_notes(const Song* s) {
    return (const Note*)(asset_music + MUSIC_HEADER) + s->offset;
}

static const float OCTAVE4[12] = {
    261.63f, 277.18f, 293.66f, 311.13f, 329.63f, 349.23f, 369.99f, 392.00f, 415.30f, 440.00f, 466.16f, 493.88f};

static float midi_hz(int note) {
    int octave = note / 12 - 5;
    float f = OCTAVE4[note % 12];
    return octave >= 0 ? f * (float)(1 << octave) : f / (float)(1 << -octave);
}

// --- State ---------------------------------------------------------------------------------------------------

static int station = -1, song = -1; // song: a single song (the theme) when no station is on
static double clock_ms; // runs all the time: the radio is "live"
static double song_ms;
static float phase, sub_phase, eng_phase, siren_phase, siren_t;
static float lead_env;
static float engine_speed, engine_level;
static bool siren;
static uint32_t noise_state = 22222;

// Echo for a little space.
#define ECHO_LEN 9600
static float echo[ECHO_LEN];
static int echo_pos;

typedef struct {
    int type;
    float t, len, gain, f;
} Voice;

enum { V_SHOT, V_BOOM, V_HIT, V_PICK, V_CRASH };
#define VOICES 12
static Voice voices[VOICES];

static float noise(void) {
    noise_state ^= noise_state << 13;
    noise_state ^= noise_state >> 17;
    noise_state ^= noise_state << 5;
    return (float)(int32_t)noise_state * (1.0f / 2147483648.0f);
}

static void voice(int type, float len, float gain, float f) {
    int slot = 0;
    float oldest = -1;
    for(int i = 0; i < VOICES; i++) {
        if(voices[i].len <= 0) {
            slot = i;
            break;
        }
        if(voices[i].t > oldest) {
            oldest = voices[i].t;
            slot = i;
        }
    }
    voices[slot] = (Voice){type, 0, len, gain, f};
}

void audio_init(void) {
    mem_set(echo, 0, sizeof(echo));
    mem_set(voices, 0, sizeof(voices));
}

int audio_stations(void) {
    return STATION_COUNT;
}

const char* audio_station_name(int s) {
    return s >= 0 && s < STATION_COUNT ? STATIONS[s].name : "Radio off";
}

static const Song* station_song(int s, double now, double* t) {
    double pos = now - (double)STATIONS[s].length_ms * (double)(long)(now / STATIONS[s].length_ms);
    const Song* sg = &SONGS[PLAYLIST[STATIONS[s].first]];
    for(int i = 0; i < STATIONS[s].count; i++) {
        sg = &SONGS[PLAYLIST[STATIONS[s].first + i]];
        if(pos < sg->length_ms) break;
        pos -= sg->length_ms;
    }
    *t = pos;
    return sg;
}

const char* audio_now_playing(int s) {
    static char buf[80];
    if(s < 0 || s >= STATION_COUNT) return "";
    double t;
    const Song* sg = station_song(s, clock_ms, &t);
    buf[0] = 0;
    str_cat(str_cat(str_cat(buf, sg->artist), " - "), sg->title);
    return buf;
}

void audio_radio(int s) {
    station = s;
    if(s >= 0) song = -1;
}

void audio_music(int s) {
    if(s == song && station < 0) return;
    song = s;
    song_ms = 0;
    if(s >= 0) station = -1;
}

void audio_engine(float speed) {
    engine_speed = speed;
}

void sfx_shot(int weapon) {
    if(weapon == W_ROCKET) voice(V_BOOM, 0.5f, 0.35f, 70);
    else if(weapon == W_SHOTGUN) voice(V_SHOT, 0.22f, 0.55f, 0);
    else voice(V_SHOT, weapon == W_SMG ? 0.07f : 0.12f, 0.4f, 0);
}

void sfx_explosion(void) {
    voice(V_BOOM, 1.4f, 0.9f, 55);
}

void sfx_hit(void) {
    voice(V_HIT, 0.08f, 0.35f, 140);
}

void sfx_pickup(void) {
    voice(V_PICK, 0.25f, 0.25f, 660);
}

void sfx_crash(float strength) {
    voice(V_CRASH, 0.25f, m_clamp(strength, 0.2f, 1) * 0.6f, 0);
}

void sfx_siren(bool on) {
    siren = on;
}

// --- Synthesis ------------------------------------------------------------------------------------------------

static float note_freq(const Note* n, float t) {
    float f = midi_hz(n->note);
    int slide = n->fx >> 4;
    if(slide && t < SLIDE_MS) {
        float from = midi_hz(n->note + slide - 8);
        f = from + (f - from) * t / SLIDE_MS;
    }
    if((n->fx & FX_KICK) && t < KICK_MS) f *= 1.0f + 1.5f * (1.0f - t / KICK_MS);
    if((n->fx & FX_VIB) && t > SLIDE_MS) {
        float ph = t - VIB_PERIOD_MS * (float)(int)(t / VIB_PERIOD_MS);
        float tri = ph < VIB_PERIOD_MS / 2 ? ph / (VIB_PERIOD_MS / 2) : 2.0f - ph / (VIB_PERIOD_MS / 2);
        f *= 1.0f + 0.015f * (tri * 2.0f - 1.0f);
    }
    return f;
}

// One sample of the song at time t (ms) into it.
static float music_sample(const Song* sg, double t, float rate) {
    const Note* notes = song_notes(sg);
    // Find the note: songs are short, and this walks from the start only once per sample batch
    // in practice because the caller keeps t moving forwards (see the cache below).
    static const Song* cached_song;
    static int idx;
    static double idx_start;
    if(cached_song != sg || t < idx_start) {
        cached_song = sg;
        idx = 0;
        idx_start = 0;
    }
    while(idx < sg->count - 1 && t >= idx_start + notes[idx].units * sg->unit_ms) {
        idx_start += notes[idx].units * sg->unit_ms;
        idx++;
    }
    const Note* n = &notes[idx];
    float in_note = (float)(t - idx_start), len = (float)(n->units * sg->unit_ms);
    bool on = n->note != 0 && ((n->fx & FX_LEG) || in_note + GAP_MS < len) && !((n->fx & FX_SHORT) && in_note >= SHORT_MS);
    float target = on ? 1.0f : 0.0f;
    lead_env += (target - lead_env) * (on ? 0.02f : 0.004f);
    if(lead_env < 0.0005f && !on) return 0;
    float f = n->note ? note_freq(n, in_note) : 0;
    if(n->fx & FX_KICK) {
        // A drum: a falling sine with a click.
        phase += f / rate;
        if(phase >= 1) phase -= 1;
        float k = m_sin(phase * 2 * PI) * 0.9f;
        return k * lead_env * (in_note < 6 ? 1.3f : 1.0f);
    }
    if(n->fx & FX_SHORT) {
        // Hats and muted plucks: filtered noise with a little pitch.
        phase += f / rate;
        if(phase >= 1) phase -= 1;
        return (noise() * 0.35f + (phase < 0.5f ? 0.25f : -0.25f)) * lead_env * 0.7f;
    }
    phase += f / rate;
    if(phase >= 1) phase -= 1;
    sub_phase += f * 0.5f / rate;
    if(sub_phase >= 1) sub_phase -= 1;
    // Lead: a mellow pulse wave plus a saw, with a sine an octave down for body.
    float pulse = phase < 0.42f ? 0.5f : -0.5f;
    float saw = phase * 2 - 1;
    float sub = m_sin(sub_phase * 2 * PI);
    return (pulse * 0.45f + saw * 0.25f + sub * 0.35f) * lead_env;
}

static float lp_state, music_lp;

void game_audio(int16_t* out, int frames, int rate) {
    float ms_per = 1000.0f / rate;
    for(int i = 0; i < frames; i++) {
        float m = 0;
        clock_ms += ms_per;
        if(station >= 0) {
            double t;
            const Song* sg = station_song(station, clock_ms, &t);
            m = music_sample(sg, t, (float)rate) * 0.30f;
        } else if(song >= 0) {
            song_ms += ms_per;
            if(song_ms >= SONGS[song].length_ms) song_ms -= SONGS[song].length_ms;
            m = music_sample(&SONGS[song], song_ms, (float)rate) * 0.34f;
        }
        // Soften the square edges.
        music_lp += (m - music_lp) * 0.35f;
        m = music_lp;

        // Engine: a low buzz that rises with speed.
        float want = engine_speed > 0 ? 0.08f + 0.06f * engine_speed : 0;
        engine_level += (want - engine_level) * 0.001f;
        float fx = 0;
        if(engine_level > 0.001f) {
            eng_phase += (38 + 90 * engine_speed) / rate;
            if(eng_phase >= 1) eng_phase -= 1;
            fx += (eng_phase * 2 - 1 + (eng_phase < 0.3f ? 0.4f : 0)) * engine_level;
        }
        // Siren, far off: a two-tone wail.
        if(siren) {
            siren_t += 1.0f / rate;
            float f = ((int)(siren_t * 1.4f) & 1) ? 720 : 960;
            siren_phase += f / rate;
            if(siren_phase >= 1) siren_phase -= 1;
            fx += m_sin(siren_phase * 2 * PI) * 0.035f;
        }
        for(int v = 0; v < VOICES; v++) {
            Voice* vc = &voices[v];
            if(vc->len <= 0) continue;
            float k = 1 - vc->t / vc->len;
            if(k <= 0) {
                vc->len = 0;
                continue;
            }
            float s = 0;
            switch(vc->type) {
            case V_SHOT:
                s = noise() * k * k;
                break;
            case V_BOOM:
                vc->f *= 0.99995f;
                s = (noise() * 0.7f + m_sin(vc->t * vc->f * 2 * PI) * 0.6f) * k * k;
                break;
            case V_HIT:
                s = m_sin(vc->t * vc->f * 2 * PI) * k;
                break;
            case V_PICK:
                s = (m_sin(vc->t * (vc->t < 0.1f ? vc->f : vc->f * 1.5f) * 2 * PI) > 0 ? 0.5f : -0.5f) * k;
                break;
            case V_CRASH:
                s = noise() * k * (0.6f + 0.4f * m_sin(vc->t * 90 * 2 * PI));
                break;
            }
            fx += s * vc->gain;
            vc->t += 1.0f / rate;
        }
        // A gentle low-pass on the noise-heavy effects.
        lp_state += (fx - lp_state) * 0.45f;
        float mixv = m + lp_state;
        // Echo on the music only.
        float e = echo[echo_pos];
        echo[echo_pos] = m + e * 0.35f;
        echo_pos = (echo_pos + 1) % ECHO_LEN;
        mixv += e * 0.25f;
        if(mixv > 1) mixv = 1;
        if(mixv < -1) mixv = -1;
        out[i] = (int16_t)(mixv * 30000);
    }
}
