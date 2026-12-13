// The local music library: one folder per track with audio, cover, metadata and lyrics.
#ifndef SURCO_LIBRARY_H
#define SURCO_LIBRARY_H

#include "raylib.h"
#include <stdbool.h>

#define MAX_LANGS 10
#define PEAKS 480

typedef enum { DISC_VINYL, DISC_CD, DISC_PICTURE, DISC_COUNT } DiscStyle;
typedef enum { FINISH_GLOSS, FINISH_MATTE, FINISH_CLEAR, FINISH_MARBLE, FINISH_COUNT } DiscFinish;

typedef struct {
    const char *code;   // ISO 639-1 (folder/file name)
    const char *code3;  // ISO 639-2 (ID3 USLT)
    const char *name;   // native name
    const char *tag;    // short label for pills
} Language;

extern const Language LANGS[MAX_LANGS];
int lang_index(const char *code);
int lang_index3(const char *code3);

typedef struct {
    float t;    // seconds, -1 when the line has no timestamp
    char *text; // UTF-8, owned
} LyricLine;

typedef struct {
    int count, cap;
    LyricLine *lines;
} Lyrics;

void lyrics_free(Lyrics *l);
void lyrics_parse(Lyrics *l, const char *text);          // LRC or plain text
char *lyrics_to_lrc(const Lyrics *l);                     // malloc'd
char *lyrics_to_plain(const Lyrics *l);                   // malloc'd, no timestamps
bool lyrics_synced(const Lyrics *l);
int lyrics_line_at(const Lyrics *l, float t);             // -1 before first line

typedef struct {
    char id[17];
    char dir[1024];
    char title[160];
    char artist[160];
    char album[160];
    char genre[64];
    int year;
    int track_no;
    float duration;
    Color accent;
    Color vinyl;
    DiscStyle disc;
    DiscFinish finish;
    bool accent_auto;     // accent taken from the cover
    bool cover_generated; // no real cover yet
    char orig_lang[4];
    unsigned lang_mask;   // which LANGS have a lyrics file
    int plays;
    bool fav;
    double added, last_played;
    float peaks[PEAKS];
    bool has_peaks;

    // runtime
    Texture2D thumb;      // 512px with mipmaps
    int thumb_state;      // 0 not loaded, 2 decoding, 1 loaded, -1 failed
    int thumb_gen;        // bumps when the cover texture changes (caches key on it)
    Texture2D blur;       // tiny texture for blurred backgrounds
    bool deleted;
} Track;

typedef struct {
    Track **items;
    int count, cap;
    int version; // bumped on every change, views rebuild caches when it moves
} Library;

extern Library LIB;

void lib_load_all(void);
void lib_free_all(void);
Track *lib_get(const char *id);
bool lib_save_meta(Track *t);
void lib_path(const Track *t, const char *file, char *out, int cap);
void lib_lyrics_path(const Track *t, int lang, char *out, int cap);
bool lib_load_lyrics(Track *t, int lang, Lyrics *out);
bool lib_save_lyrics(Track *t, int lang, const Lyrics *l); // empty lyrics delete the file
void lib_delete(Track *t);
void lib_touch(void);

// Imports an mp3 or .surco. Returns the track or NULL; `err` gets a message.
// MP3 imports are thread safe and NOT added to LIB (call lib_add_track on the
// main thread); .surco imports must run on the main thread and are added.
Track *lib_import(const char *path, char *err, int errcap);
bool lib_is_pack(const char *path);
void lib_add_track(Track *t);
// Replaces the cover with an image file (crop to square, resize, recompute accent).
bool lib_set_cover(Track *t, const char *image_path, char *err, int errcap);
bool lib_export_mp3(Track *t, const char *dest, char *err, int errcap);
bool lib_export_pack(Track *t, const char *dest, char *err, int errcap);

// Thumbnails: lib_thumb() queues a background decode and returns NULL until the
// texture is ready. lib_thumb_budget_reset() (once per frame) uploads finished ones.
Texture2D *lib_thumb(Track *t);
void lib_thumb_budget_reset(void);
// True while covers are being decoded or wait to be uploaded.
bool lib_thumbs_busy(void);
void lib_thumbs_flush(void); // waits for pending decodes (tools only)
void lib_unload_textures(Track *t);

// Albums: groups of tracks with the same album + artist (single = one track).
typedef struct {
    char title[160];
    char artist[160];
    Track *tracks[64];
    int count;
    Track *lead; // provides cover and disc style
} Album;

int lib_albums(Album **out); // rebuilt when LIB.version changes; do not free
// Fills `buf` (caller owned) and returns the count. sort: 0 recent, 1 A-Z, 2 artist, 3 plays.
int lib_query(Track **buf, int cap, int sort, const char *filter, int only_fav, const char *genre);
void lib_sorted(Track ***out, int *count, int sort, const char *filter, int only_fav, const char *genre);

const char *lib_display_artist(const Track *t);
const char *lib_display_title(const Track *t);
bool text_matches(const char *hay, const char *needle); // accent and case insensitive

#endif
