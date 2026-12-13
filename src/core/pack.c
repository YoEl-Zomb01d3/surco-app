#include "i18n.h"
#include "pack.h"
#include "library.h"
#include "platform.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK_MAGIC "SURCOPK1"
#define PACK_VERSION 1
#define PACK_MAX_FILES 32
#define PACK_MAX_FILE (300u * 1024u * 1024u)

static const char *FIXED[] = { "meta.ini", "audio.mp3", "cover.jpg", "peaks.bin" };

bool pack_name_allowed(const char *name) {
    for (size_t i = 0; i < sizeof FIXED / sizeof *FIXED; i++)
        if (!strcmp(name, FIXED[i])) return true;
    // lyrics/<code>.lrc with a known language code
    if (!strncmp(name, "lyrics/", 7)) {
        const char *c = name + 7;
        const char *dot = strchr(c, '.');
        if (!dot || strcmp(dot, ".lrc") || dot - c > 3) return false;
        char code[4] = {0};
        memcpy(code, c, (size_t)(dot - c));
        return lang_index(code) >= 0;
    }
    return false;
}

static void put32(unsigned char *p, uint32_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = v >> 24; }
static uint32_t get32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

bool pack_write(const char *track_dir, const char *dest, char *err, int errcap) {
    const char *names[PACK_MAX_FILES];
    char lyr[MAX_LANGS][24];
    int count = 0;
    char path[PATH_MAX_LEN];
    for (size_t i = 0; i < sizeof FIXED / sizeof *FIXED; i++) {
        snprintf(path, sizeof path, "%s/%s", track_dir, FIXED[i]);
        if (plat_file_exists(path)) names[count++] = FIXED[i];
    }
    for (int l = 0; l < MAX_LANGS; l++) {
        snprintf(lyr[l], sizeof lyr[l], "lyrics/%s.lrc", LANGS[l].code);
        snprintf(path, sizeof path, "%s/%s", track_dir, lyr[l]);
        if (plat_file_exists(path)) names[count++] = lyr[l];
    }
    char tmp[PATH_MAX_LEN + 8];
    snprintf(tmp, sizeof tmp, "%s.part", dest);
    FILE *f = fopen(tmp, "wb");
    if (!f) { snprintf(err, errcap, T("No se pudo crear el archivo")); return false; }
    unsigned char h[16];
    memcpy(h, PACK_MAGIC, 8);
    put32(h + 8, PACK_VERSION);
    put32(h + 12, (uint32_t)count);
    bool ok = fwrite(h, 1, 16, f) == 16;
    for (int i = 0; ok && i < count; i++) {
        snprintf(path, sizeof path, "%s/%s", track_dir, names[i]);
        size_t size;
        unsigned char *data = plat_read_file(path, &size);
        if (!data) { ok = false; break; }
        unsigned char e[6];
        uint16_t nl = (uint16_t)strlen(names[i]);
        e[0] = nl & 0xFF; e[1] = nl >> 8;
        put32(e + 2, (uint32_t)size);
        ok = fwrite(e, 1, 2, f) == 2 && fwrite(names[i], 1, nl, f) == nl &&
             fwrite(e + 2, 1, 4, f) == 4 && fwrite(data, 1, size, f) == size;
        free(data);
    }
    if (fclose(f) != 0) ok = false;
    if (!ok || !plat_rename(tmp, dest)) {
        plat_remove_file(tmp);
        snprintf(err, errcap, T("Error al escribir el paquete"));
        return false;
    }
    return true;
}

typedef struct {
    char name[64];
    const unsigned char *data;
    uint32_t size;
} Entry;

static int parse(const unsigned char *buf, size_t size, Entry *out, char *err, int errcap) {
    if (size < 16 || memcmp(buf, PACK_MAGIC, 8)) { snprintf(err, errcap, T("No es un paquete .surco")); return -1; }
    if (get32(buf + 8) > PACK_VERSION) { snprintf(err, errcap, T("Paquete de una versión más nueva de Surco")); return -1; }
    uint32_t count = get32(buf + 12);
    if (count > PACK_MAX_FILES) { snprintf(err, errcap, T("Paquete dañado")); return -1; }
    size_t pos = 16;
    for (uint32_t i = 0; i < count; i++) {
        if (pos + 2 > size) goto bad;
        uint16_t nl = buf[pos] | (buf[pos + 1] << 8);
        pos += 2;
        if (nl == 0 || nl >= sizeof out[i].name || pos + nl + 4 > size) goto bad;
        memcpy(out[i].name, buf + pos, nl);
        out[i].name[nl] = 0;
        pos += nl;
        uint32_t fs = get32(buf + pos);
        pos += 4;
        if (fs > PACK_MAX_FILE || fs > size - pos) goto bad;
        if (!pack_name_allowed(out[i].name)) { snprintf(err, errcap, T("Archivo no permitido en el paquete: %s"), out[i].name); return -1; }
        for (uint32_t j = 0; j < i; j++) if (!strcmp(out[j].name, out[i].name)) goto bad;
        out[i].data = buf + pos;
        out[i].size = fs;
        pos += fs;
    }
    return (int)count;
bad:
    snprintf(err, errcap, T("Paquete dañado o incompleto"));
    return -1;
}

bool pack_peek_id(const char *src, char id[17]) {
    size_t size;
    unsigned char *buf = plat_read_file(src, &size);
    if (!buf) return false;
    Entry e[PACK_MAX_FILES];
    char err[128];
    int n = parse(buf, size, e, err, sizeof err);
    bool found = false;
    for (int i = 0; i < n && !found; i++) {
        if (strcmp(e[i].name, "meta.ini")) continue;
        const char *p = (const char *)e[i].data, *end = p + e[i].size;
        while (p < end) {
            if (end - p > 3 && !strncmp(p, "id=", 3)) {
                int k = 0;
                p += 3;
                while (p < end && k < 16 && ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f'))) id[k++] = *p++;
                id[k] = 0;
                found = k == 16;
                break;
            }
            while (p < end && *p != '\n') p++;
            p++;
        }
    }
    free(buf);
    return found;
}

bool pack_read(const char *src, const char *dest_dir, char *err, int errcap) {
    size_t size;
    unsigned char *buf = plat_read_file(src, &size);
    if (!buf) { snprintf(err, errcap, T("No se pudo leer el archivo")); return false; }
    Entry e[PACK_MAX_FILES];
    int n = parse(buf, size, e, err, errcap);
    bool has_audio = false;
    for (int i = 0; i < n; i++) if (!strcmp(e[i].name, "audio.mp3")) has_audio = true;
    if (n >= 0 && !has_audio) { snprintf(err, errcap, T("El paquete no trae audio")); n = -1; }
    if (n < 0) { free(buf); return false; }
    char path[PATH_MAX_LEN];
    snprintf(path, sizeof path, "%s/lyrics", dest_dir);
    plat_mkdirs(path);
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
        snprintf(path, sizeof path, "%s/%s", dest_dir, e[i].name);
        ok = plat_write_file(path, e[i].data, e[i].size);
    }
    free(buf);
    if (!ok) snprintf(err, errcap, T("No se pudo guardar el contenido del paquete"));
    return ok;
}
