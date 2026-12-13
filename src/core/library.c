#include "i18n.h"
#include "library.h"

#include <stdatomic.h>
#include "imaging.h"
#include "id3.h"
#include "pack.h"
#include "platform.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

Library LIB;

static const char *FILES[] = { "meta.ini", "audio.mp3", "cover.jpg", "peaks.bin" };

static void lib_root(char *out, int cap) { snprintf(out, (size_t)cap, "%s/library", plat_data_dir()); }

void lib_path(const Track *t, const char *file, char *out, int cap) { snprintf(out, (size_t)cap, "%s/%s", t->dir, file); }

void lib_lyrics_path(const Track *t, int lang, char *out, int cap) {
    snprintf(out, (size_t)cap, "%s/lyrics/%s.lrc", t->dir, LANGS[lang].code);
}

void lib_touch(void) { LIB.version++; }

const char *lib_display_artist(const Track *t) { return t->artist[0] ? t->artist : T("Artista desconocido"); }
const char *lib_display_title(const Track *t) { return t->title[0] ? t->title : "Sin título"; }

// ------------------------------------------------------------ meta.ini

static void hex_color(char *out, Color c) { snprintf(out, 8, "#%02X%02X%02X", c.r, c.g, c.b); }
static Color parse_color(const char *s, Color def) {
    if (!s || s[0] != '#' || strlen(s) < 7) return def;
    unsigned v = (unsigned)strtoul(s + 1, NULL, 16);
    return (Color){(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255};
}

static void clean_value(char *dst, size_t cap, const char *src) {
    size_t o = 0;
    for (; *src && o + 1 < cap; src++) dst[o++] = (*src == '\n' || *src == '\r') ? ' ' : *src;
    dst[o] = 0;
}

bool lib_save_meta(Track *t) {
    char buf[4096], a[8], v[8], title[200], artist[200], album[200], genre[80];
    hex_color(a, t->accent);
    hex_color(v, t->vinyl);
    clean_value(title, sizeof title, t->title);
    clean_value(artist, sizeof artist, t->artist);
    clean_value(album, sizeof album, t->album);
    clean_value(genre, sizeof genre, t->genre);
    int n = snprintf(buf, sizeof buf,
        "# Surco track\nid=%s\ntitle=%s\nartist=%s\nalbum=%s\ngenre=%s\nyear=%d\ntrack=%d\nduration=%.3f\n"
        "accent=%s\naccent_auto=%d\nvinyl=%s\ndisc=%d\nfinish=%d\ncover_generated=%d\nlang=%s\n"
        "plays=%d\nfav=%d\nadded=%.0f\nlast_played=%.0f\n",
        t->id, title, artist, album, genre, t->year, t->track_no, t->duration,
        a, t->accent_auto, v, t->disc, t->finish, t->cover_generated, t->orig_lang,
        t->plays, t->fav, t->added, t->last_played);
    char path[PATH_MAX_LEN];
    lib_path(t, "meta.ini", path, sizeof path);
    lib_touch();
    return plat_write_file(path, buf, (size_t)n);
}

static void apply_kv(Track *t, const char *k, const char *val) {
    if (!strcmp(k, "id")) snprintf(t->id, sizeof t->id, "%s", val);
    else if (!strcmp(k, "title")) snprintf(t->title, sizeof t->title, "%s", val);
    else if (!strcmp(k, "artist")) snprintf(t->artist, sizeof t->artist, "%s", val);
    else if (!strcmp(k, "album")) snprintf(t->album, sizeof t->album, "%s", val);
    else if (!strcmp(k, "genre")) snprintf(t->genre, sizeof t->genre, "%s", val);
    else if (!strcmp(k, "year")) t->year = atoi(val);
    else if (!strcmp(k, "track")) t->track_no = atoi(val);
    else if (!strcmp(k, "duration")) t->duration = (float)atof(val);
    else if (!strcmp(k, "accent")) t->accent = parse_color(val, t->accent);
    else if (!strcmp(k, "accent_auto")) t->accent_auto = atoi(val) != 0;
    else if (!strcmp(k, "vinyl")) t->vinyl = parse_color(val, t->vinyl);
    else if (!strcmp(k, "disc")) { int d = atoi(val); t->disc = (d >= 0 && d < DISC_COUNT) ? (DiscStyle)d : DISC_VINYL; }
    else if (!strcmp(k, "finish")) { int d = atoi(val); t->finish = (d >= 0 && d < FINISH_COUNT) ? (DiscFinish)d : FINISH_GLOSS; }
    else if (!strcmp(k, "cover_generated")) t->cover_generated = atoi(val) != 0;
    else if (!strcmp(k, "lang")) { if (lang_index(val) >= 0) snprintf(t->orig_lang, sizeof t->orig_lang, "%s", val); }
    else if (!strcmp(k, "plays")) t->plays = atoi(val);
    else if (!strcmp(k, "fav")) t->fav = atoi(val) != 0;
    else if (!strcmp(k, "added")) t->added = atof(val);
    else if (!strcmp(k, "last_played")) t->last_played = atof(val);
}

static void track_defaults(Track *t) {
    t->accent = (Color){61, 79, 224, 255};
    t->vinyl = (Color){18, 18, 20, 255};
    t->accent_auto = true;
    snprintf(t->orig_lang, sizeof t->orig_lang, "en");
}

static void scan_langs(Track *t) {
    t->lang_mask = 0;
    char p[PATH_MAX_LEN];
    for (int i = 0; i < MAX_LANGS; i++) {
        lib_lyrics_path(t, i, p, sizeof p);
        if (plat_file_exists(p)) t->lang_mask |= 1u << i;
    }
}

static void load_peaks(Track *t) {
    char p[PATH_MAX_LEN];
    lib_path(t, "peaks.bin", p, sizeof p);
    size_t n;
    unsigned char *d = plat_read_file(p, &n);
    t->has_peaks = d && n == PEAKS;
    if (t->has_peaks) for (int i = 0; i < PEAKS; i++) t->peaks[i] = d[i] / 255.0f;
    free(d);
}

static Track *load_track_dir(const char *dir) {
    char p[PATH_MAX_LEN];
    snprintf(p, sizeof p, "%s/meta.ini", dir);
    size_t n;
    char *txt = (char *)plat_read_file(p, &n);
    if (!txt) return NULL;
    Track *t = calloc(1, sizeof *t);
    track_defaults(t);
    snprintf(t->dir, sizeof t->dir, "%s", dir);
    for (char *line = strtok(txt, "\n"); line; line = strtok(NULL, "\n")) {
        size_t l = strlen(line);
        if (l && line[l - 1] == '\r') line[l - 1] = 0;
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        apply_kv(t, line, eq + 1);
    }
    free(txt);
    snprintf(p, sizeof p, "%s/audio.mp3", dir);
    if (!t->id[0] || !plat_file_exists(p)) { free(t); return NULL; }
    scan_langs(t);
    load_peaks(t);
    return t;
}

void lib_add_track(Track *t) {
    if (LIB.count == LIB.cap) {
        LIB.cap = LIB.cap ? LIB.cap * 2 : 64;
        LIB.items = realloc(LIB.items, sizeof *LIB.items * (size_t)LIB.cap);
    }
    LIB.items[LIB.count++] = t;
    lib_touch();
}

void lib_load_all(void) {
    char root[PATH_MAX_LEN];
    lib_root(root, sizeof root);
    plat_mkdirs(root);
    FilePathList list = LoadDirectoryFiles(root);
    for (unsigned i = 0; i < list.count; i++) {
        if (!plat_dir_exists(list.paths[i])) continue;
        Track *t = load_track_dir(list.paths[i]);
        if (t) lib_add_track(t);
    }
    UnloadDirectoryFiles(list);
}

void lib_unload_textures(Track *t) {
    if (t->thumb_state == 2) return; // a decode is in flight; it will land and be reused
    if (t->thumb_state == 1) {
        UnloadTexture(t->thumb);
        UnloadTexture(t->blur);
    }
    t->thumb_state = 0;
    t->thumb_gen++;
}

void lib_free_all(void) {
    for (int i = 0; i < LIB.count; i++) { lib_unload_textures(LIB.items[i]); free(LIB.items[i]); }
    free(LIB.items);
    memset(&LIB, 0, sizeof LIB);
}

Track *lib_get(const char *id) {
    for (int i = 0; i < LIB.count; i++) if (!strcmp(LIB.items[i]->id, id)) return LIB.items[i];
    return NULL;
}

// ------------------------------------------------------------ lyrics files

bool lib_load_lyrics(Track *t, int lang, Lyrics *out) {
    memset(out, 0, sizeof *out);
    if (lang < 0) return false;
    char p[PATH_MAX_LEN];
    lib_lyrics_path(t, lang, p, sizeof p);
    size_t n;
    char *txt = (char *)plat_read_file(p, &n);
    if (!txt) return false;
    lyrics_parse(out, txt);
    free(txt);
    return true;
}

bool lib_save_lyrics(Track *t, int lang, const Lyrics *l) {
    char p[PATH_MAX_LEN];
    lib_lyrics_path(t, lang, p, sizeof p);
    int nonblank = 0;
    for (int i = 0; i < l->count; i++) if (l->lines[i].text[0]) nonblank = 1;
    bool ok;
    if (!nonblank) {
        plat_remove_file(p);
        ok = true;
    } else {
        char d[PATH_MAX_LEN];
        snprintf(d, sizeof d, "%s/lyrics", t->dir);
        plat_mkdirs(d);
        char *s = lyrics_to_lrc(l);
        ok = plat_write_file(p, s, strlen(s));
        free(s);
    }
    scan_langs(t);
    lib_touch();
    return ok;
}

// ------------------------------------------------------------ delete

void lib_delete(Track *t) {
    char p[PATH_MAX_LEN];
    for (size_t i = 0; i < sizeof FILES / sizeof *FILES; i++) { lib_path(t, FILES[i], p, sizeof p); plat_remove_file(p); }
    for (int i = 0; i < MAX_LANGS; i++) { lib_lyrics_path(t, i, p, sizeof p); plat_remove_file(p); }
    snprintf(p, sizeof p, "%s/lyrics", t->dir);
    plat_remove_dir(p);
    plat_remove_dir(t->dir);
    lib_unload_textures(t);
    for (int i = 0; i < LIB.count; i++) {
        if (LIB.items[i] == t) {
            memmove(LIB.items + i, LIB.items + i + 1, sizeof *LIB.items * (size_t)(LIB.count - i - 1));
            LIB.count--;
            break;
        }
    }
    t->deleted = true; // freed at exit: views may still hold the pointer this frame
    lib_touch();
}

// ------------------------------------------------------------ cover

static bool save_cover_image(Track *t, Image img, bool generated) {
    Image sq = img_square(img, 1200);
    t->accent = img_accent(sq, t->title);
    t->accent_auto = true;
    t->cover_generated = generated;
    size_t size = 0;
    unsigned char *jpg = img_encode_jpg(sq, 90, &size);
    UnloadImage(sq);
    if (!jpg) return false;
    char p[PATH_MAX_LEN];
    lib_path(t, "cover.jpg", p, sizeof p);
    bool ok = plat_write_file(p, jpg, size);
    free(jpg);
    lib_unload_textures(t);
    return ok;
}

static const char *ext_for_mime(const char *mime, const unsigned char *d, size_t n) {
    if (n > 4 && d[0] == 0x89 && d[1] == 'P') return ".png";
    if (n > 3 && d[0] == 0xFF && d[1] == 0xD8) return ".jpg";
    if (mime && strstr(mime, "png")) return ".png";
    return ".jpg";
}

bool lib_set_cover(Track *t, const char *image_path, char *err, int errcap) {
    size_t n;
    unsigned char *d = plat_read_file(image_path, &n);
    if (!d) { snprintf(err, (size_t)errcap, T("No se pudo leer la imagen")); return false; }
    Image img = LoadImageFromMemory(ext_for_mime(NULL, d, n), d, (int)n);
    free(d);
    if (!img.data) { snprintf(err, (size_t)errcap, T("Formato no soportado: usa JPG o PNG")); return false; }
    bool ok = save_cover_image(t, img, false);
    UnloadImage(img);
    if (!ok) snprintf(err, (size_t)errcap, T("No se pudo guardar la portada"));
    lib_save_meta(t);
    return ok;
}

// ------------------------------------------------------------ import

static void compute_peaks_and_duration(Track *t, const unsigned char *mp3, size_t n) {
    Wave w = LoadWaveFromMemory(".mp3", mp3, (int)n);
    if (!w.data || !w.frameCount) return;
    t->duration = (float)w.frameCount / (float)w.sampleRate;
    unsigned ch = w.channels ? w.channels : 1;
    unsigned per = w.frameCount / PEAKS;
    if (per < 1) per = 1;
    float maxv = 0.0001f;
    float raw[PEAKS] = {0};
    for (int b = 0; b < PEAKS; b++) {
        unsigned start = (unsigned)b * per;
        double acc = 0;
        unsigned cnt = 0;
        for (unsigned f = start; f < start + per && f < w.frameCount; f += 4) {
            float s;
            if (w.sampleSize == 32) s = ((float *)w.data)[(size_t)f * ch];
            else if (w.sampleSize == 16) s = ((short *)w.data)[(size_t)f * ch] / 32768.0f;
            else s = (((unsigned char *)w.data)[(size_t)f * ch] - 128) / 128.0f;
            acc += (double)s * s;
            cnt++;
        }
        raw[b] = cnt ? sqrtf((float)(acc / cnt)) : 0;
        if (raw[b] > maxv) maxv = raw[b];
    }
    unsigned char bytes[PEAKS];
    for (int b = 0; b < PEAKS; b++) {
        t->peaks[b] = raw[b] / maxv;
        bytes[b] = (unsigned char)(t->peaks[b] * 255.0f);
    }
    t->has_peaks = true;
    char p[PATH_MAX_LEN];
    lib_path(t, "peaks.bin", p, sizeof p);
    plat_write_file(p, bytes, PEAKS);
    UnloadWave(w);
}

static void title_from_filename(char *out, size_t cap, const char *path) {
    const char *base = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    snprintf(out, cap, "%s", base);
    char *dot = strrchr(out, '.');
    if (dot) *dot = 0;
    for (char *p = out; *p; p++) if (*p == '_') *p = ' ';
}

static void apply_surco_txxx(Track *t, const Id3Info *info) {
    const char *v;
    if ((v = id3_txxx(info, "SURCO_DISC"))) apply_kv(t, "disc", v);
    if ((v = id3_txxx(info, "SURCO_FINISH"))) apply_kv(t, "finish", v);
    if ((v = id3_txxx(info, "SURCO_VINYL"))) apply_kv(t, "vinyl", v);
    if ((v = id3_txxx(info, "SURCO_ACCENT"))) { apply_kv(t, "accent", v); t->accent_auto = false; }
    if ((v = id3_txxx(info, "SURCO_LANG"))) apply_kv(t, "lang", v);
}

static void import_uslt(Track *t, const Id3Info *info) {
    const char *times = id3_txxx(info, "SURCO_TIMES");
    // Without SURCO_LANG the first lyrics frame is the original language.
    if (!id3_txxx(info, "SURCO_LANG") && info->uslt_count > 0) {
        int li = lang_index3(info->uslt[0].lang3);
        if (li >= 0) snprintf(t->orig_lang, sizeof t->orig_lang, "%s", LANGS[li].code);
    }
    int orig = lang_index(t->orig_lang);
    for (int i = 0; i < info->uslt_count; i++) {
        int li = lang_index3(info->uslt[i].lang3);
        if (li < 0) li = orig >= 0 ? orig : 0; // "XXX"/unknown → original
        if (t->lang_mask & (1u << li)) continue;
        Lyrics l = {0};
        lyrics_parse(&l, info->uslt[i].text);
        if (times && li == orig && !lyrics_synced(&l)) {
            const char *p = times;
            for (int k = 0; k < l.count && *p; k++) {
                l.lines[k].t = (float)atof(p);
                p = strchr(p, ',');
                if (!p) break;
                p++;
            }
        }
        lib_save_lyrics(t, li, &l);
        lyrics_free(&l);
    }
}

static Track *import_mp3(const char *path, char *err, int errcap) {
    size_t n;
    unsigned char *data = plat_read_file(path, &n);
    if (!data) { snprintf(err, (size_t)errcap, T("No se pudo leer el archivo")); return NULL; }
    size_t ab, ae;
    id3_audio_range(data, n, &ab, &ae);
    // quick sanity check: an MPEG frame sync must appear soon after the tag
    bool sync = false;
    for (size_t i = ab; i + 1 < ae && i < ab + 8192; i++)
        if (data[i] == 0xFF && (data[i + 1] & 0xE0) == 0xE0) { sync = true; break; }
    if (!sync) { free(data); snprintf(err, (size_t)errcap, T("No parece un MP3 válido")); return NULL; }

    Track *t = calloc(1, sizeof *t);
    track_defaults(t);
    plat_random_id(t->id);
    char root[PATH_MAX_LEN];
    lib_root(root, sizeof root);
    snprintf(t->dir, sizeof t->dir, "%s/%s", root, t->id);
    plat_mkdirs(t->dir);
    char p[PATH_MAX_LEN];
    lib_path(t, "audio.mp3", p, sizeof p);
    if (!plat_write_file(p, data, n)) {
        free(data); free(t);
        snprintf(err, (size_t)errcap, T("No se pudo copiar el audio (¿disco lleno?)"));
        return NULL;
    }
    t->added = plat_now();

    Id3Info info;
    bool tagged = id3_read(data, n, &info);
    if (tagged) {
        snprintf(t->title, sizeof t->title, "%s", info.title);
        snprintf(t->artist, sizeof t->artist, "%s", info.artist);
        snprintf(t->album, sizeof t->album, "%s", info.album);
        snprintf(t->genre, sizeof t->genre, "%s", info.genre);
        t->year = info.year;
        t->track_no = info.track_no;
        apply_surco_txxx(t, &info);
    }
    if (!t->title[0]) title_from_filename(t->title, sizeof t->title, path);

    bool covered = false;
    if (tagged && info.pic) {
        Image img = LoadImageFromMemory(ext_for_mime(info.pic_mime, info.pic, info.pic_size), info.pic, (int)info.pic_size);
        if (img.data) { covered = save_cover_image(t, img, false); UnloadImage(img); }
    }
    if (!covered) {
        Image img = img_generate_cover(t->title, t->artist);
        save_cover_image(t, img, true);
        UnloadImage(img);
    }
    if (tagged) {
        const char *acc = id3_txxx(&info, "SURCO_ACCENT");
        if (acc) { apply_kv(t, "accent", acc); t->accent_auto = false; }
        import_uslt(t, &info);
        id3_free(&info);
    }
    compute_peaks_and_duration(t, data, n);
    free(data);
    if (t->duration <= 0) {
        lib_delete(t);
        snprintf(err, (size_t)errcap, T("No se pudo decodificar el audio"));
        return NULL;
    }
    lib_save_meta(t);
    return t; // the caller adds it on the main thread
}

static Track *import_pack(const char *path, char *err, int errcap) {
    char id[17];
    if (!pack_peek_id(path, id)) { snprintf(err, (size_t)errcap, T("Paquete .surco inválido")); return NULL; }
    char root[PATH_MAX_LEN], tmpdir[PATH_MAX_LEN], final[PATH_MAX_LEN];
    lib_root(root, sizeof root);
    char rnd[17];
    plat_random_id(rnd);
    snprintf(tmpdir, sizeof tmpdir, "%s/.import-%s", root, rnd);
    plat_mkdirs(tmpdir);
    Track probe = {0};
    snprintf(probe.dir, sizeof probe.dir, "%s", tmpdir);
    if (!pack_read(path, tmpdir, err, errcap)) {
        lib_delete(&probe);
        return NULL;
    }
    // Replace an existing copy of the same song.
    Track *old = lib_get(id);
    bool keep_stats = old != NULL;
    int plays = old ? old->plays : 0;
    bool fav = old ? old->fav : false;
    if (old) lib_delete(old);
    snprintf(final, sizeof final, "%s/%s", root, id);
    if (plat_dir_exists(final)) { Track ghost = {0}; snprintf(ghost.dir, sizeof ghost.dir, "%s", final); lib_delete(&ghost); }
    if (!plat_rename(tmpdir, final)) {
        lib_delete(&probe);
        snprintf(err, (size_t)errcap, T("No se pudo instalar el paquete"));
        return NULL;
    }
    Track *t = load_track_dir(final);
    if (!t) { snprintf(err, (size_t)errcap, T("El paquete no trae metadatos válidos")); return NULL; }
    t->added = plat_now();
    if (keep_stats) { t->plays = plays; t->fav = fav; }
    if (!t->has_peaks || t->duration <= 0) {
        char p[PATH_MAX_LEN];
        lib_path(t, "audio.mp3", p, sizeof p);
        size_t n;
        unsigned char *d = plat_read_file(p, &n);
        if (d) { compute_peaks_and_duration(t, d, n); free(d); }
    }
    char cp[PATH_MAX_LEN];
    lib_path(t, "cover.jpg", cp, sizeof cp);
    if (!plat_file_exists(cp)) {
        Image img = img_generate_cover(t->title, t->artist);
        save_cover_image(t, img, true);
        UnloadImage(img);
    }
    lib_save_meta(t);
    lib_add_track(t);
    return t;
}

bool lib_is_pack(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot && (!strcmp(dot, ".surco") || !strcmp(dot, ".SURCO"));
}

Track *lib_import(const char *path, char *err, int errcap) {
    err[0] = 0;
    const char *dot = strrchr(path, '.');
    if (dot && (!strcmp(dot, ".surco") || !strcmp(dot, ".SURCO"))) return import_pack(path, err, errcap);
    if (dot && (!strcmp(dot, ".mp3") || !strcmp(dot, ".MP3") || !strcmp(dot, ".Mp3"))) return import_mp3(path, err, errcap);
    snprintf(err, (size_t)errcap, T("Solo se aceptan archivos .mp3 y .surco"));
    return NULL;
}

// ------------------------------------------------------------ export

bool lib_export_mp3(Track *t, const char *dest, char *err, int errcap) {
    char p[PATH_MAX_LEN];
    lib_path(t, "audio.mp3", p, sizeof p);
    size_t n;
    unsigned char *audio = plat_read_file(p, &n);
    if (!audio) { snprintf(err, (size_t)errcap, T("Falta el audio de la canción")); return false; }
    size_t ab, ae;
    id3_audio_range(audio, n, &ab, &ae);

    Id3Info info = {0};
    snprintf(info.title, sizeof info.title, "%s", t->title);
    snprintf(info.artist, sizeof info.artist, "%s", t->artist);
    snprintf(info.album, sizeof info.album, "%s", t->album);
    snprintf(info.genre, sizeof info.genre, "%s", t->genre);
    info.year = t->year;
    info.track_no = t->track_no;
    lib_path(t, "cover.jpg", p, sizeof p);
    info.pic = plat_read_file(p, &info.pic_size);
    snprintf(info.pic_mime, sizeof info.pic_mime, "image/jpeg");

    char vbuf[5][16];
    snprintf(vbuf[0], 16, "%d", t->disc);
    snprintf(vbuf[1], 16, "%d", t->finish);
    hex_color(vbuf[2], t->vinyl);
    hex_color(vbuf[3], t->accent);
    snprintf(vbuf[4], 16, "%s", t->orig_lang);
    const char *keys[5] = {"SURCO_DISC", "SURCO_FINISH", "SURCO_VINYL", "SURCO_ACCENT", "SURCO_LANG"};
    for (int i = 0; i < 5; i++) {
        snprintf(info.txxx[info.txxx_count].desc, 64, "%s", keys[i]);
        info.txxx[info.txxx_count++].value = strdup(vbuf[i]);
    }
    int orig = lang_index(t->orig_lang);
    // Original first so simple players pick it.
    int order[MAX_LANGS], no = 0;
    if (orig >= 0) order[no++] = orig;
    for (int i = 0; i < MAX_LANGS; i++) if (i != orig) order[no++] = i;
    for (int k = 0; k < no && info.uslt_count < ID3_MAX_USLT; k++) {
        int li = order[k];
        if (!(t->lang_mask & (1u << li))) continue;
        Lyrics l;
        if (!lib_load_lyrics(t, li, &l)) continue;
        Id3Lyrics *u = &info.uslt[info.uslt_count++];
        memcpy(u->lang3, LANGS[li].code3, 4);
        u->text = lyrics_to_plain(&l);
        if (li == orig && lyrics_synced(&l)) {
            size_t cap = (size_t)l.count * 12 + 8, o = 0;
            char *s = malloc(cap);
            s[0] = 0;
            for (int i = 0; i < l.count; i++) o += (size_t)snprintf(s + o, cap - o, "%s%.2f", i ? "," : "", l.lines[i].t);
            snprintf(info.txxx[info.txxx_count].desc, 64, "SURCO_TIMES");
            info.txxx[info.txxx_count++].value = s;
        }
        lyrics_free(&l);
    }
    size_t tag_size;
    unsigned char *tag = id3_build(&info, &tag_size);
    id3_free(&info);

    size_t total = tag_size + (ae - ab);
    unsigned char *out = malloc(total);
    memcpy(out, tag, tag_size);
    memcpy(out + tag_size, audio + ab, ae - ab);
    free(tag);
    free(audio);
    bool ok = plat_write_file(dest, out, total);
    free(out);
    if (!ok) snprintf(err, (size_t)errcap, T("No se pudo escribir el MP3"));
    return ok;
}

bool lib_export_pack(Track *t, const char *dest, char *err, int errcap) {
    lib_save_meta(t);
    return pack_write(t->dir, dest, err, errcap);
}

// ------------------------------------------------------------ textures
//
// Covers are decoded on a worker thread (JPEG decode + resize is the slow part)
// and uploaded to the GPU on the main thread, a few per frame, so scrolling a
// big library never stalls a frame.

#define THUMB_Q 512
typedef struct { Track *t; Image img, blur; bool ok; } ThumbJob;
static Track *g_req[THUMB_Q];
static ThumbJob g_done[THUMB_Q];
static int g_req_head, g_req_tail, g_done_head, g_done_tail;
static atomic_flag g_tlock = ATOMIC_FLAG_INIT;
static atomic_int g_worker_on;

static void tlock(void) { while (atomic_flag_test_and_set_explicit(&g_tlock, memory_order_acquire)) {} }
static void tunlock(void) { atomic_flag_clear_explicit(&g_tlock, memory_order_release); }

static void thumb_worker(void *arg) {
    (void)arg;
    for (;;) {
        tlock();
        if (g_req_head == g_req_tail) { atomic_store(&g_worker_on, 0); tunlock(); return; }
        Track *t = g_req[g_req_head];
        g_req_head = (g_req_head + 1) % THUMB_Q;
        tunlock();
        ThumbJob j = {.t = t};
        char p[PATH_MAX_LEN];
        lib_path(t, "cover.jpg", p, sizeof p);
        size_t n;
        unsigned char *d = plat_read_file(p, &n);
        if (d) {
            j.img = LoadImageFromMemory(".jpg", d, (int)n);
            free(d);
        }
        if (j.img.data) {
            ImageFormat(&j.img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            if (j.img.width > 512) ImageResize(&j.img, 512, 512);
            j.blur = ImageCopy(j.img);
            ImageResize(&j.blur, 16, 16);
            j.ok = true;
        }
        for (;;) { // wait for room in the done queue
            tlock();
            int next = (g_done_tail + 1) % THUMB_Q;
            if (next != g_done_head) { g_done[g_done_tail] = j; g_done_tail = next; tunlock(); break; }
            tunlock();
        }
    }
}

static int g_upload_budget = 4;
bool lib_thumbs_busy(void) {
    tlock();
    bool busy = g_req_head != g_req_tail || g_done_head != g_done_tail;
    tunlock();
    return busy || atomic_load(&g_worker_on);
}

void lib_thumb_budget_reset(void) {
    g_upload_budget = 4;
    // upload finished decodes
    for (;;) {
        tlock();
        if (g_done_head == g_done_tail || g_upload_budget <= 0) { tunlock(); break; }
        ThumbJob j = g_done[g_done_head];
        g_done_head = (g_done_head + 1) % THUMB_Q;
        tunlock();
        Track *t = j.t;
        if (!j.ok) { t->thumb_state = -1; continue; }
        t->thumb = LoadTextureFromImage(j.img);
        GenTextureMipmaps(&t->thumb);
        SetTextureFilter(t->thumb, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(t->thumb, TEXTURE_WRAP_CLAMP);
        t->blur = LoadTextureFromImage(j.blur);
        SetTextureFilter(t->blur, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(t->blur, TEXTURE_WRAP_CLAMP);
        UnloadImage(j.img);
        UnloadImage(j.blur);
        t->thumb_state = 1;
        t->thumb_gen++;
        g_upload_budget--;
    }
}

Texture2D *lib_thumb(Track *t) {
    if (!t) return NULL;
    if (t->thumb_state == 1) return &t->thumb;
    if (t->thumb_state != 0) return NULL; // loading or failed
    tlock();
    int next = (g_req_tail + 1) % THUMB_Q;
    if (next == g_req_head) { tunlock(); return NULL; } // queue full, ask again next frame
    g_req[g_req_tail] = t;
    g_req_tail = next;
    t->thumb_state = 2;
    bool start = !atomic_load(&g_worker_on);
    if (start) atomic_store(&g_worker_on, 1);
    tunlock();
    if (start && !plat_thread(thumb_worker, NULL)) { atomic_store(&g_worker_on, 0); thumb_worker(NULL); }
    return NULL;
}

// Synchronous variant for tools and the first frame of screenshots.
void lib_thumbs_flush(void) {
    while (atomic_load(&g_worker_on)) plat_sleep_ms(1);
    for (int i = 0; i < 64; i++) lib_thumb_budget_reset();
}

// ------------------------------------------------------------ search & sort

// Folds UTF-8 to lowercase ASCII where possible (á→a, Ñ→n, Б→б).
static void fold(const char *s, char *out, size_t cap) {
    static const char *from = "ÀÁÂÃÄÅàáâãäåÈÉÊËèéêëÌÍÎÏìíîïÒÓÔÕÖòóôõöÙÚÛÜùúûüÑñÇç";
    static const char *to = "aaaaaaaaaaaaeeeeeeeeiiiiiiiioooooooooouuuuuuuunncc";
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && o + 4 < cap) {
        if (*p < 0x80) { out[o++] = (char)tolower(*p); p++; continue; }
        int len = (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : 4;
        if (len == 2) {
            const char *f = from;
            int idx = 0, hit = -1;
            while (*f) {
                if ((unsigned char)f[0] == p[0] && (unsigned char)f[1] == p[1]) { hit = idx; break; }
                f += 2; idx++;
            }
            if (hit >= 0) { out[o++] = to[hit]; p += 2; continue; }
            unsigned cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            if (cp >= 0x410 && cp <= 0x42F) cp += 0x20; // Cyrillic upper → lower
            out[o++] = (char)(0xC0 | (cp >> 6));
            out[o++] = (char)(0x80 | (cp & 0x3F));
            p += 2;
            continue;
        }
        for (int i = 0; i < len && *p; i++) out[o++] = (char)*p++;
    }
    out[o] = 0;
}

bool text_matches(const char *hay, const char *needle) {
    if (!needle || !*needle) return true;
    char a[512], b[256];
    fold(hay, a, sizeof a);
    fold(needle, b, sizeof b);
    return strstr(a, b) != NULL;
}

static int g_sort_mode;
static int cmp_tracks(const void *pa, const void *pb) {
    const Track *a = *(Track *const *)pa, *b = *(Track *const *)pb;
    int r = 0;
    switch (g_sort_mode) {
    case 1: r = strcasecmp(lib_display_title(a), lib_display_title(b)); break;
    case 2:
        r = strcasecmp(lib_display_artist(a), lib_display_artist(b));
        if (!r) r = strcasecmp(a->album, b->album);
        if (!r) r = a->track_no - b->track_no;
        break;
    case 3: r = b->plays - a->plays; break;
    default: r = (a->added < b->added) - (a->added > b->added); break;
    }
    if (!r) r = strcmp(a->id, b->id);
    return r;
}

int lib_query(Track **buf, int cap, int sort, const char *filter, int only_fav, const char *genre) {
    int n = 0;
    for (int i = 0; i < LIB.count; i++) {
        Track *t = LIB.items[i];
        if (only_fav && !t->fav) continue;
        if (genre && *genre && strcasecmp(t->genre, genre)) continue;
        if (filter && *filter) {
            char all[600];
            snprintf(all, sizeof all, "%s %s %s %s", t->title, t->artist, t->album, t->genre);
            if (!text_matches(all, filter)) continue;
        }
        if (n < cap) buf[n++] = t;
    }
    g_sort_mode = sort;
    qsort(buf, (size_t)n, sizeof *buf, cmp_tracks);
    return n;
}

void lib_sorted(Track ***out, int *count, int sort, const char *filter, int only_fav, const char *genre) {
    static Track **buf;
    static int cap;
    if (cap < LIB.count + 1) { cap = LIB.count + 64; buf = realloc(buf, sizeof *buf * (size_t)cap); }
    *count = lib_query(buf, cap, sort, filter, only_fav, genre);
    *out = buf;
}

static int cmp_album_tracks(const void *pa, const void *pb) {
    const Track *a = *(Track *const *)pa, *b = *(Track *const *)pb;
    if (a->track_no != b->track_no) return (a->track_no ? a->track_no : 999) - (b->track_no ? b->track_no : 999);
    return strcasecmp(a->title, b->title);
}

static double album_added(const Album *al) {
    double m = 0;
    for (int i = 0; i < al->count; i++) if (al->tracks[i]->added > m) m = al->tracks[i]->added;
    return m;
}
static int cmp_albums(const void *pa, const void *pb) {
    double a = album_added(pa), b = album_added(pb);
    return (a < b) - (a > b);
}

int lib_albums(Album **out) {
    static Album *albums;
    static int n, cap, built_version = -1;
    if (built_version != LIB.version) {
        n = 0;
        for (int i = 0; i < LIB.count; i++) {
            Track *t = LIB.items[i];
            Album *dst = NULL;
            if (t->album[0]) {
                for (int k = 0; k < n; k++)
                    if (!strcasecmp(albums[k].title, t->album) && !strcasecmp(albums[k].artist, lib_display_artist(t)) && albums[k].count < 64) { dst = &albums[k]; break; }
            }
            if (!dst) {
                if (n == cap) { cap = cap ? cap * 2 : 64; albums = realloc(albums, sizeof *albums * (size_t)cap); }
                dst = &albums[n++];
                memset(dst, 0, sizeof *dst);
                snprintf(dst->title, sizeof dst->title, "%s", t->album[0] ? t->album : lib_display_title(t));
                snprintf(dst->artist, sizeof dst->artist, "%s", lib_display_artist(t));
            }
            dst->tracks[dst->count++] = t;
        }
        for (int k = 0; k < n; k++) {
            qsort(albums[k].tracks, (size_t)albums[k].count, sizeof(Track *), cmp_album_tracks);
            albums[k].lead = albums[k].tracks[0];
        }
        qsort(albums, (size_t)n, sizeof *albums, cmp_albums);
        built_version = LIB.version;
    }
    *out = albums;
    return n;
}
