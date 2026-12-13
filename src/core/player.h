// Playback queue, audio stream and spectrum analysis.
#ifndef SURCO_PLAYER_H
#define SURCO_PLAYER_H

#include "library.h"

#define BANDS 32

typedef enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE } RepeatMode;

typedef struct {
    Track *cur;
    Music music;
    bool loaded, playing;
    unsigned char *data;
    Track **queue;
    int *order;
    int qn, qcap, qpos;
    bool shuffle;
    RepeatMode repeat;
    float volume;
    bool muted;
    float bands[BANDS];
    float level;
    bool counted;
    Lyrics lyrics[MAX_LANGS];
    int lyrics_version;
    int show_lang; // translation shown under each line, -1 = none
} Player;

extern Player PL;

void player_init(void);
void player_shutdown(void);
void player_update(void);
void player_play_list(Track **list, int n, int start);
void player_play_track(Track *t);
// False when the system has no usable audio output.
bool player_audio_ok(void);
void player_toggle(void);
void player_next(void);
void player_prev(void);
void player_seek(float seconds);
float player_time(void);
float player_length(void);
void player_set_volume(float v);
void player_toggle_shuffle(void);
void player_cycle_repeat(void);
void player_forget(Track *t);
void player_reload_lyrics(void);
const Lyrics *player_lyrics(int lang);

#endif
