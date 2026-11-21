#pragma once

#include <stdbool.h>
#include <stdint.h>

// Music on the Flipper's speaker: the loading-screen theme and the car radio.
void gtf_music_start(void); // the loading theme, from the top
void gtf_music_update(void); // call every few milliseconds while playing
void gtf_music_stop(void);
bool gtf_music_playing(void);
uint32_t gtf_music_length_ms(void); // of the loading theme
uint32_t gtf_music_bar_ms(void);

// The car radio. Stations play "live": tuning in joins the broadcast where it is.
uint8_t gtf_radio_count(void);
const char* gtf_radio_name(int station);
const char* gtf_radio_genre(int station);
void gtf_radio_tune(int station); // -1 switches the radio off
int gtf_radio_station(void); // -1 when the radio is off
void gtf_radio_now_playing(int station, const char** artist, const char** title);
