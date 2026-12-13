// Minimal ID3v2 reader (2.2/2.3/2.4) and ID3v2.3 writer.
#ifndef SURCO_ID3_H
#define SURCO_ID3_H

#include <stdbool.h>
#include <stddef.h>

#define ID3_MAX_USLT 12
#define ID3_MAX_TXXX 16

typedef struct {
    char lang3[4];
    char *text; // UTF-8, owned
} Id3Lyrics;

typedef struct {
    char desc[64];
    char *value; // UTF-8, owned
} Id3Txxx;

typedef struct {
    char title[160], artist[160], album[160], genre[64];
    int year, track_no;
    unsigned char *pic; // owned
    size_t pic_size;
    char pic_mime[32];
    Id3Lyrics uslt[ID3_MAX_USLT];
    int uslt_count;
    Id3Txxx txxx[ID3_MAX_TXXX];
    int txxx_count;
} Id3Info;

// Parses the tag at the start of `data`. Returns false when there is none.
bool id3_read(const unsigned char *data, size_t size, Id3Info *out);
void id3_free(Id3Info *info);
const char *id3_txxx(const Id3Info *info, const char *desc);

// Range of the raw MPEG audio after removing ID3v2 (start) and ID3v1 (end) tags.
void id3_audio_range(const unsigned char *data, size_t size, size_t *begin, size_t *end);

// Builds an ID3v2.3 tag (UTF-16 text). Returns malloc'd bytes.
unsigned char *id3_build(const Id3Info *info, size_t *out_size);

#endif
