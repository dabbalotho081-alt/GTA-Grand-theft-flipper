#pragma once

#include <stdbool.h>
#include <stdint.h>

// Loading-screen theme played on the Flipper's speaker.
void gtf_music_start(void);
void gtf_music_update(void);
void gtf_music_stop(void);
bool gtf_music_playing(void);
uint32_t gtf_music_length_ms(void);
uint32_t gtf_music_bar_ms(void);
