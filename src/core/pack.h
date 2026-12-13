// .surco package: one song with everything the app needs (audio, cover, metadata,
// lyrics in every language). Layout, all integers little-endian:
//   "SURCOPK1"                magic (8 bytes)
//   u32 version (1)  u32 count
//   count × { u16 name_len, name (UTF-8), u32 size, bytes }
// Only whitelisted names are accepted when reading (files come from the web).
#ifndef SURCO_PACK_H
#define SURCO_PACK_H

#include <stdbool.h>

// Writes every allowed file of `track_dir` into `dest`.
bool pack_write(const char *track_dir, const char *dest, char *err, int errcap);
// Extracts `src` into `dest_dir` (created). Returns false on any invalid entry.
bool pack_read(const char *src, const char *dest_dir, char *err, int errcap);
// Reads only meta.ini's "id=" value (to know where to extract).
bool pack_peek_id(const char *src, char id[17]);
bool pack_name_allowed(const char *name);

#endif
