#include "id3.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *GENRES[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal",
    "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk",
    "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
    "Alternative Rock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic",
    "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta",
    "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes",
    "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock",
};

// ------------------------------------------------------------ helpers

static uint32_t be32(const unsigned char *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint32_t be24(const unsigned char *p) { return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]; }
static uint32_t syncsafe(const unsigned char *p) { return ((uint32_t)(p[0] & 0x7f) << 21) | ((uint32_t)(p[1] & 0x7f) << 14) | ((uint32_t)(p[2] & 0x7f) << 7) | (p[3] & 0x7f); }

static size_t put_utf8(char *out, size_t o, size_t cap, uint32_t cp) {
    if (cp < 0x80) { if (o + 1 < cap) out[o++] = (char)cp; }
    else if (cp < 0x800) { if (o + 2 < cap) { out[o++] = (char)(0xC0 | (cp >> 6)); out[o++] = (char)(0x80 | (cp & 0x3F)); } }
    else if (cp < 0x10000) { if (o + 3 < cap) { out[o++] = (char)(0xE0 | (cp >> 12)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); } }
    else if (o + 4 < cap) { out[o++] = (char)(0xF0 | (cp >> 18)); out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[o++] = (char)(0x80 | (cp & 0x3F)); }
    return o;
}

// Decodes an encoded string. Returns bytes consumed including the terminator.
static size_t decode_str(int enc, const unsigned char *p, size_t n, char *out, size_t cap) {
    size_t o = 0, i = 0;
    if (cap == 0) return 0;
    if (enc == 0) { // ISO-8859-1
        for (; i < n && p[i]; i++) o = put_utf8(out, o, cap, p[i]);
        if (i < n) i++;
    } else if (enc == 3) { // UTF-8
        for (; i < n && p[i]; i++) if (o + 1 < cap) out[o++] = (char)p[i];
        if (i < n) i++;
    } else { // UTF-16 (1 = BOM, 2 = BE)
        int le = 0;
        if (enc == 1 && n >= 2) {
            if (p[0] == 0xFF && p[1] == 0xFE) { le = 1; i = 2; }
            else if (p[0] == 0xFE && p[1] == 0xFF) { le = 0; i = 2; }
            else le = 1;
        }
        while (i + 1 < n) {
            uint32_t u = le ? (uint32_t)(p[i] | (p[i + 1] << 8)) : (uint32_t)((p[i] << 8) | p[i + 1]);
            i += 2;
            if (u == 0) break;
            if (u >= 0xD800 && u < 0xDC00 && i + 1 < n) {
                uint32_t u2 = le ? (uint32_t)(p[i] | (p[i + 1] << 8)) : (uint32_t)((p[i] << 8) | p[i + 1]);
                if (u2 >= 0xDC00 && u2 < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (u2 - 0xDC00); i += 2; }
            }
            if (u == 0xFEFF) continue; // stray BOM in multi-value strings
            o = put_utf8(out, o, cap, u);
        }
    }
    out[o] = 0;
    return i;
}

static size_t skip_str(int enc, const unsigned char *p, size_t n) {
    size_t i = 0;
    if (enc == 1 || enc == 2) {
        while (i + 1 < n && (p[i] || p[i + 1])) i += 2;
        return i + 1 < n ? i + 2 : n;
    }
    while (i < n && p[i]) i++;
    return i < n ? i + 1 : n;
}

static char *decode_alloc(int enc, const unsigned char *p, size_t n) {
    size_t cap = n * 3 / 2 + 8;
    char *s = malloc(cap);
    decode_str(enc, p, n, s, cap);
    return s;
}

static void set_genre(char *out, size_t cap, const char *raw) {
    // "(17)", "17", "(17)Rock" or a name
    const char *p = raw;
    if (*p == '(') {
        int n = atoi(p + 1);
        const char *close = strchr(p, ')');
        if (close && close[1]) { snprintf(out, cap, "%s", close + 1); return; }
        if (n >= 0 && n < (int)(sizeof GENRES / sizeof *GENRES)) { snprintf(out, cap, "%s", GENRES[n]); return; }
    }
    int digits = *p != 0;
    for (const char *q = p; *q; q++) if (*q < '0' || *q > '9') { digits = 0; break; }
    if (digits) {
        int n = atoi(p);
        if (n >= 0 && n < (int)(sizeof GENRES / sizeof *GENRES)) { snprintf(out, cap, "%s", GENRES[n]); return; }
    }
    snprintf(out, cap, "%s", raw);
}

static size_t deunsync(unsigned char *p, size_t n) {
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        p[o++] = p[i];
        if (p[i] == 0xFF && i + 1 < n && p[i + 1] == 0x00) i++;
    }
    return o;
}

// ------------------------------------------------------------ reader

static void handle_frame(Id3Info *info, const char *id, const unsigned char *d, size_t n, int v22) {
    if (n < 1) return;
    int enc = d[0];
    char tmp[512];
    if (id[0] == 'T' && strcmp(id, "TXXX") && strcmp(id, "TXX")) {
        decode_str(enc, d + 1, n - 1, tmp, sizeof tmp);
        if (!strcmp(id, "TIT2") || !strcmp(id, "TT2")) snprintf(info->title, sizeof info->title, "%s", tmp);
        else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1")) snprintf(info->artist, sizeof info->artist, "%s", tmp);
        else if ((!strcmp(id, "TPE2") || !strcmp(id, "TP2")) && !info->artist[0]) snprintf(info->artist, sizeof info->artist, "%s", tmp);
        else if (!strcmp(id, "TALB") || !strcmp(id, "TAL")) snprintf(info->album, sizeof info->album, "%s", tmp);
        else if (!strcmp(id, "TCON") || !strcmp(id, "TCO")) set_genre(info->genre, sizeof info->genre, tmp);
        else if (!strcmp(id, "TYER") || !strcmp(id, "TYE") || !strcmp(id, "TDRC")) { int y = atoi(tmp); if (y > 0) info->year = y; }
        else if (!strcmp(id, "TRCK") || !strcmp(id, "TRK")) info->track_no = atoi(tmp);
        return;
    }
    if ((!strcmp(id, "TXXX") || !strcmp(id, "TXX")) && info->txxx_count < ID3_MAX_TXXX) {
        Id3Txxx *x = &info->txxx[info->txxx_count];
        size_t used = decode_str(enc, d + 1, n - 1, x->desc, sizeof x->desc);
        if (1 + used > n) return;
        x->value = decode_alloc(enc, d + 1 + used, n - 1 - used);
        info->txxx_count++;
        return;
    }
    if ((!strcmp(id, "USLT") || !strcmp(id, "ULT")) && info->uslt_count < ID3_MAX_USLT && n > 4) {
        Id3Lyrics *l = &info->uslt[info->uslt_count];
        memcpy(l->lang3, d + 1, 3);
        l->lang3[3] = 0;
        for (int i = 0; i < 3; i++) if (l->lang3[i] >= 'A' && l->lang3[i] <= 'Z') l->lang3[i] += 32;
        size_t used = skip_str(enc, d + 4, n - 4);
        if (4 + used > n) return;
        l->text = decode_alloc(enc, d + 4 + used, n - 4 - used);
        info->uslt_count++;
        return;
    }
    if (!strcmp(id, "APIC") || !strcmp(id, "PIC")) {
        size_t i = 1;
        char mime[32] = "";
        if (v22) {
            if (n < 5) return;
            snprintf(mime, sizeof mime, "image/%.3s", (const char *)d + 1);
            i = 4;
        } else {
            size_t m = 0;
            while (i < n && d[i]) { if (m < sizeof mime - 1) mime[m++] = (char)d[i]; i++; }
            mime[m] = 0;
            i++;
        }
        if (i >= n) return;
        int type = d[i++];
        i += skip_str(enc, d + i, n - i);
        if (i >= n) return;
        if (info->pic && type != 3) return; // keep the front cover
        free(info->pic);
        info->pic_size = n - i;
        info->pic = malloc(info->pic_size);
        memcpy(info->pic, d + i, info->pic_size);
        snprintf(info->pic_mime, sizeof info->pic_mime, "%s", mime);
    }
}

bool id3_read(const unsigned char *data, size_t size, Id3Info *out) {
    memset(out, 0, sizeof *out);
    if (size < 10 || memcmp(data, "ID3", 3)) return false;
    int ver = data[3];
    int flags = data[5];
    size_t tag = syncsafe(data + 6);
    if (ver < 2 || ver > 4 || 10 + tag > size) return false;

    unsigned char *body = malloc(tag + 1);
    memcpy(body, data + 10, tag);
    size_t n = tag;
    if ((flags & 0x80) && ver < 4) n = deunsync(body, n);

    size_t pos = 0;
    if (flags & 0x40 && ver >= 3 && n >= 4) {
        size_t ext = ver == 3 ? be32(body) + 4 : syncsafe(body);
        pos = ext;
    }
    int v22 = ver == 2;
    size_t hdr = v22 ? 6 : 10;
    while (pos + hdr <= n) {
        char id[5] = {0};
        memcpy(id, body + pos, v22 ? 3 : 4);
        if (!id[0]) break; // padding
        size_t fsize;
        int fflags = 0;
        if (v22) fsize = be24(body + pos + 3);
        else if (ver == 4) fsize = syncsafe(body + pos + 4);
        else fsize = be32(body + pos + 4);
        if (!v22) fflags = (body[pos + 8] << 8) | body[pos + 9];
        pos += hdr;
        if (fsize > n - pos) break;
        unsigned char *fd = body + pos;
        size_t fn = fsize;
        int skip = 0;
        if (ver == 3 && (fflags & 0x00C0)) skip = 1; // compressed/encrypted
        if (ver == 4) {
            if (fflags & 0x000C) skip = 1;
            if (fflags & 0x0001) { if (fn < 4) skip = 1; else { fd += 4; fn -= 4; } }
            if (!skip && (fflags & 0x0002)) {
                unsigned char *copy = malloc(fn);
                memcpy(copy, fd, fn);
                size_t m = deunsync(copy, fn);
                handle_frame(out, id, copy, m, v22);
                free(copy);
                skip = 1;
            }
        }
        if (!skip) handle_frame(out, id, fd, fn, v22);
        pos += fsize;
    }
    free(body);
    return true;
}

void id3_free(Id3Info *info) {
    free(info->pic);
    for (int i = 0; i < info->uslt_count; i++) free(info->uslt[i].text);
    for (int i = 0; i < info->txxx_count; i++) free(info->txxx[i].value);
    memset(info, 0, sizeof *info);
}

const char *id3_txxx(const Id3Info *info, const char *desc) {
    for (int i = 0; i < info->txxx_count; i++)
        if (!strcmp(info->txxx[i].desc, desc)) return info->txxx[i].value;
    return NULL;
}

void id3_audio_range(const unsigned char *data, size_t size, size_t *begin, size_t *end) {
    size_t b = 0;
    while (b + 10 <= size && !memcmp(data + b, "ID3", 3)) {
        size_t t = 10 + syncsafe(data + b + 6);
        if (data[b + 5] & 0x10) t += 10; // footer
        if (b + t > size) break;
        b += t;
    }
    size_t e = size;
    if (e >= b + 128 && !memcmp(data + e - 128, "TAG", 3)) e -= 128;
    *begin = b;
    *end = e;
}

// ------------------------------------------------------------ writer

typedef struct { unsigned char *p; size_t n, cap; } Buf;

static void buf_put(Buf *b, const void *d, size_t n) {
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2 + 1024;
        b->p = realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
}
static void buf_byte(Buf *b, unsigned char c) { buf_put(b, &c, 1); }

// UTF-8 → UTF-16LE with BOM and a terminator when `term`.
static void buf_utf16(Buf *b, const char *s, int term) {
    buf_byte(b, 0xFF);
    buf_byte(b, 0xFE);
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        uint32_t cp;
        if (*p < 0x80) cp = *p++;
        else if ((*p & 0xE0) == 0xC0 && p[1]) { cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) { cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
        else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) { cp = ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F); p += 4; }
        else { cp = '?'; p++; }
        if (cp >= 0x10000) {
            cp -= 0x10000;
            uint16_t hi = (uint16_t)(0xD800 + (cp >> 10)), lo = (uint16_t)(0xDC00 + (cp & 0x3FF));
            buf_byte(b, hi & 0xFF); buf_byte(b, hi >> 8);
            buf_byte(b, lo & 0xFF); buf_byte(b, lo >> 8);
        } else {
            buf_byte(b, cp & 0xFF);
            buf_byte(b, (unsigned char)(cp >> 8));
        }
    }
    if (term) { buf_byte(b, 0); buf_byte(b, 0); }
}

static void frame_begin(Buf *b, const char *id, size_t *mark) {
    buf_put(b, id, 4);
    *mark = b->n;
    unsigned char z[6] = {0};
    buf_put(b, z, 6);
}
static void frame_end(Buf *b, size_t mark) {
    size_t sz = b->n - mark - 6;
    b->p[mark] = (unsigned char)(sz >> 24);
    b->p[mark + 1] = (unsigned char)(sz >> 16);
    b->p[mark + 2] = (unsigned char)(sz >> 8);
    b->p[mark + 3] = (unsigned char)sz;
}

static void text_frame(Buf *b, const char *id, const char *s) {
    if (!s || !*s) return;
    size_t m;
    frame_begin(b, id, &m);
    buf_byte(b, 1);
    buf_utf16(b, s, 0);
    frame_end(b, m);
}

unsigned char *id3_build(const Id3Info *info, size_t *out_size) {
    Buf b = {0};
    unsigned char hdr[10] = {'I', 'D', '3', 3, 0, 0, 0, 0, 0, 0};
    buf_put(&b, hdr, 10);
    char num[16];
    text_frame(&b, "TIT2", info->title);
    text_frame(&b, "TPE1", info->artist);
    text_frame(&b, "TALB", info->album);
    text_frame(&b, "TCON", info->genre);
    if (info->year > 0) { snprintf(num, sizeof num, "%d", info->year); text_frame(&b, "TYER", num); }
    if (info->track_no > 0) { snprintf(num, sizeof num, "%d", info->track_no); text_frame(&b, "TRCK", num); }
    for (int i = 0; i < info->txxx_count; i++) {
        size_t m;
        frame_begin(&b, "TXXX", &m);
        buf_byte(&b, 1);
        buf_utf16(&b, info->txxx[i].desc, 1);
        buf_utf16(&b, info->txxx[i].value ? info->txxx[i].value : "", 0);
        frame_end(&b, m);
    }
    for (int i = 0; i < info->uslt_count; i++) {
        size_t m;
        frame_begin(&b, "USLT", &m);
        buf_byte(&b, 1);
        buf_put(&b, info->uslt[i].lang3, 3);
        buf_utf16(&b, "", 1);
        buf_utf16(&b, info->uslt[i].text ? info->uslt[i].text : "", 0);
        frame_end(&b, m);
    }
    if (info->pic && info->pic_size) {
        size_t m;
        frame_begin(&b, "APIC", &m);
        buf_byte(&b, 0);
        const char *mime = info->pic_mime[0] ? info->pic_mime : "image/jpeg";
        buf_put(&b, mime, strlen(mime) + 1);
        buf_byte(&b, 3); // front cover
        buf_byte(&b, 0); // empty description
        buf_put(&b, info->pic, info->pic_size);
        frame_end(&b, m);
    }
    unsigned char pad[512] = {0};
    buf_put(&b, pad, sizeof pad);
    size_t body = b.n - 10;
    b.p[6] = (body >> 21) & 0x7f;
    b.p[7] = (body >> 14) & 0x7f;
    b.p[8] = (body >> 7) & 0x7f;
    b.p[9] = body & 0x7f;
    *out_size = b.n;
    return b.p;
}
