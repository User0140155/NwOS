#ifndef NWOS_AUDIO_H
#define NWOS_AUDIO_H

#include <stdint.h>


#define AUDIO_VOLUME_DEFAULT 50

int audio_init(void);
int audio_ready(void);

void audio_set_volume(int percent);
int audio_volume(void);

int audio_play_wav(const uint8_t* wav, uint32_t size);

void audio_service(void);
void audio_stop(void);
void audio_wait(void);
int audio_is_playing(void);

void audio_player_service(void);
int audio_player_handle_key(int key, uint8_t modifiers);
void audio_player_stop(void);
int audio_player_active(void);
int audio_player_paused(void);

int  audio_file_open(const char* path);      /* length in ms, 0 = cannot play */
int  audio_file_state(void);                 /* 0 stopped, 1 playing, 2 paused */
void audio_file_toggle(void);
int  audio_file_position(void);              /* ms */
void audio_file_seek(int ms);

const char* audio_backend_name(void);
const char* audio_codec_name(void);

void startup_sound_start(void);

#endif
