// Actions: navigation, imports (worker thread), dialogs, exports, settings and
// keyboard shortcuts. Views call these; they never touch files directly.
#include "app.h"
#include "devtools.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

App APP;
Layout LAY;
static Track *g_export_track;

// ------------------------------------------------------------ settings

static void settings_path(char *out, int cap) { snprintf(out, (size_t)cap, "%s/settings.ini", plat_data_dir()); }

static void settings_load(void) {
    APP.set = (Settings){.dark = true, .motion = MOTION_FULL, .volume = 0.8f};
    char p[PATH_MAX_LEN];
    settings_path(p, sizeof p);
    size_t n;
    char *d = (char *)plat_read_file(p, &n);
    if (!d) return;
    char *save = NULL;
    for (char *line = strtok_r(d, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        const char *k = line, *v = eq + 1;
        if (!strcmp(k, "dark")) APP.set.dark = atoi(v) != 0;
        else if (!strcmp(k, "motion")) APP.set.motion = atoi(v) ? MOTION_SIMPLE : MOTION_FULL;
        else if (!strcmp(k, "volume")) APP.set.volume = clampf((float)atof(v), 0, 1);
        else if (!strcmp(k, "lang")) snprintf(APP.set.lang, sizeof APP.set.lang, "%s", v);
        else if (!strcmp(k, "albums")) APP.set.album_view = (!strcmp(v, "grid") || !strcmp(v, "3")) ? ALBUMS_GRID : ALBUMS_CAROUSEL;
    }
    free(d);
}

// The interface language: SURCO_LANG (for testing), the user's choice, or the system's.
static void apply_lang(void) {
    const char *env = getenv("SURCO_LANG");
    i18n_set(env && *env ? env : APP.set.lang[0] ? APP.set.lang : i18n_detect());
}

void settings_save(void) {
    if (dev_active()) return;
    char p[PATH_MAX_LEN], buf[160];
    settings_path(p, sizeof p);
    int n = snprintf(buf, sizeof buf, "dark=%d\nmotion=%d\nvolume=%.2f\nlang=%s\nalbums=%s\n", APP.set.dark, APP.set.motion == MOTION_SIMPLE, PL.volume, APP.set.lang, APP.set.album_view == ALBUMS_GRID ? "grid" : "carousel");
    plat_mkdirs(plat_data_dir());
    plat_write_file(p, buf, (size_t)n);
}

void app_set_motion(Motion m) {
    APP.set.motion = m;
    UI.reduced = m == MOTION_SIMPLE;
    settings_save();
}

void app_set_album_view(AlbumView v) {
    APP.set.album_view = v;
    settings_save();
}

void app_set_lang(const char *code) {
    snprintf(APP.set.lang, sizeof APP.set.lang, "%s", code ? code : "");
    apply_lang();
    settings_save();
}

void app_set_dark(bool dark) {
    APP.set.dark = dark;
    theme_set(dark);
    settings_save();
}

void app_init(void) {
    settings_load();
    apply_lang();
    theme_set(APP.set.dark);
    UI.reduced = APP.set.motion == MOTION_SIMPLE;
    player_set_volume(APP.set.volume);
    APP.view = VIEW_HOME;
    APP.view_t = 1;
}

void app_shutdown(void) {
    if (APP.view == VIEW_STUDIO) studio_save();
    settings_save();
}

// ------------------------------------------------------------ navigation

void app_go(ViewId v) {
    if (APP.view == VIEW_STUDIO && v != VIEW_STUDIO) studio_save();
    if (APP.np_open) app_open_nowplaying(false);
    if (v == APP.view) return;
    APP.prev_view = APP.view;
    APP.view = v;
    APP.view_t = 0;
    APP.enter_t = 0;
    APP.search_open = false;
    ui_unfocus();
    if (v == VIEW_STUDIO && !APP.studio_track) {
        Track *t = PL.cur ? PL.cur : (APP.last_imported ? APP.last_imported : (LIB.count ? LIB.items[LIB.count - 1] : NULL));
        if (t) studio_open(t);
    }
}

void app_back(void) {
    ViewId to = APP.prev_view;
    if (to == APP.view || to >= VIEW_COUNT) to = VIEW_HOME;
    if (APP.view == VIEW_ALBUM || APP.view == VIEW_ARTIST) {
        if (to == VIEW_ALBUM || to == VIEW_ARTIST) to = APP.view == VIEW_ALBUM ? VIEW_LIBRARY : VIEW_ARTISTS;
    }
    app_go(to);
}

void app_open_studio(Track *t) {
    if (APP.view == VIEW_STUDIO) studio_save();
    studio_open(t);
    app_go(VIEW_STUDIO);
}

void app_open_album(const Album *al) {
    snprintf(APP.album_title, sizeof APP.album_title, "%s", al->title);
    snprintf(APP.album_artist, sizeof APP.album_artist, "%s", al->artist);
    if (APP.view == VIEW_ALBUM) { APP.view_t = 0; APP.enter_t = 0; return; }
    app_go(VIEW_ALBUM);
}

const Album *app_current_album(void) {
    Album *all;
    int n = lib_albums(&all);
    for (int i = 0; i < n; i++)
        if (!strcmp(all[i].title, APP.album_title) && !strcmp(all[i].artist, APP.album_artist)) return &all[i];
    return NULL;
}

void app_open_artist(const char *artist) {
    snprintf(APP.artist_sel, sizeof APP.artist_sel, "%s", artist);
    app_go(VIEW_ARTIST);
}

void app_open_nowplaying(bool open) {
    if (open && !PL.cur) return;
    if (open && APP.view == VIEW_STUDIO) studio_save();
    APP.np_open = open;
    ui_unfocus();
}

void app_play_tracks(Track **list, int n, int idx) { player_play_list(list, n, idx); }
void app_play_album(const Album *al, int idx) { player_play_list((Track **)al->tracks, al->count, idx); }

void app_activate_album(const Album *al) {
    if (al->count > 1) app_open_album(al);
    else {
        if (PL.cur != al->tracks[0]) app_play_album(al, 0);
        app_open_nowplaying(true);
    }
}

void app_toggle_fav(Track *t) {
    if (!t) return;
    t->fav = !t->fav;
    lib_save_meta(t);
    LIB.version++;
    ui_toast(t->fav ? T("Agregada a favoritas") : T("Quitada de favoritas"));
}

void app_delete_track(Track *t) {
    player_forget(t);
    if (APP.studio_track == t) APP.studio_track = NULL;
    if (APP.last_imported == t) APP.last_imported = NULL;
    lib_delete(t);
    ui_toast(T("Canción eliminada"));
}

// ------------------------------------------------------------ queries

TrackList *app_tracks(TrackList *c, int sort, const char *filter, bool only_fav, const char *artist) {
    unsigned key = ui_id(filter ? filter : "", sort * 7 + only_fav) ^ (artist ? ui_id(artist, 3) : 0);
    if (c->items && c->key == key && c->version == LIB.version) return c;
    if (c->cap < LIB.count + 1) {
        c->cap = LIB.count + 64;
        c->items = realloc(c->items, sizeof *c->items * (size_t)c->cap);
    }
    c->count = lib_query(c->items, c->cap, sort, filter, only_fav, NULL);
    if (artist) {
        int k = 0;
        for (int i = 0; i < c->count; i++)
            if (!strcasecmp(lib_display_artist(c->items[i]), artist)) c->items[k++] = c->items[i];
        c->count = k;
    }
    c->key = key;
    c->version = LIB.version;
    return c;
}

// ------------------------------------------------------------ export

static void safe_name(char *out, size_t cap, Track *t, const char *ext) {
    char raw[400];
    snprintf(raw, sizeof raw, "%s - %s", lib_display_artist(t), lib_display_title(t));
    size_t o = 0;
    for (const char *p = raw; *p && o + 8 < cap; p++) {
        char c = *p;
        if (strchr("/\\:*?\"<>|", c)) c = '_';
        out[o++] = c;
    }
    out[o] = 0;
    strncat(out, ext, cap - strlen(out) - 1);
}

void app_export(Track *t, bool pack) {
    if (!t) return;
    if (APP.view == VIEW_STUDIO) studio_save();
    char name[400];
    safe_name(name, sizeof name, t, pack ? ".surco" : ".mp3");
    g_export_track = t;
    if (dev_active()) return;
    if (!plat_dialog_start(pack ? DLG_SAVE_PACK : DLG_SAVE_MP3, name)) ui_toast(T("Ya hay un diálogo abierto"));
}

// ------------------------------------------------------------ imports (worker thread)

typedef struct {
    char **paths;
    int n;
    Track **results;
    char (*errs)[160];
    atomic_int done;
    int consumed;
} ImportBatch;

static ImportBatch *g_batch;
static char **g_pending;
static int g_npending, g_cappending, g_import_ok;

static void import_worker(void *arg) {
    ImportBatch *b = arg;
    for (int i = 0; i < b->n; i++) {
        b->results[i] = lib_import(b->paths[i], b->errs[i], 160);
        atomic_store(&b->done, i + 1);
    }
}

static void start_batch(void) {
    if (g_batch || !g_npending) return;
    ImportBatch *b = calloc(1, sizeof *b);
    b->paths = g_pending;
    b->n = g_npending;
    b->results = calloc((size_t)b->n, sizeof *b->results);
    b->errs = calloc((size_t)b->n, sizeof *b->errs);
    g_pending = NULL;
    g_npending = g_cappending = 0;
    g_batch = b;
    if (!plat_thread(import_worker, b)) import_worker(b);
}

void app_import_paths(const char **paths, int n) {
    int added = 0;
    for (int i = 0; i < n; i++) {
        const char *p = paths[i];
        if (lib_is_pack(p)) {
            char err[160];
            Track *t = lib_import(p, err, sizeof err);
            if (t) { APP.last_imported = t; ui_toast(T("Paquete .surco importado: listo para escuchar")); }
            else ui_toast(err);
            continue;
        }
        if (g_npending == g_cappending) {
            g_cappending = g_cappending ? g_cappending * 2 : 16;
            g_pending = realloc(g_pending, sizeof *g_pending * (size_t)g_cappending);
        }
        g_pending[g_npending++] = strdup(p);
        added++;
    }
    if (added) {
        if (!APP.importing) { APP.import_total = 0; APP.import_done = 0; }
        APP.import_total += added;
        APP.importing = true;
    }
    start_batch();
}

void app_request_import(void) {
    if (dev_active()) return;
    if (!plat_dialog_start(DLG_OPEN_AUDIO, NULL)) ui_toast(T("Ya hay un diálogo abierto"));
}

static void poll_imports(void) {
    if (!g_batch) return;
    int done = atomic_load(&g_batch->done);
    for (; g_batch->consumed < done; g_batch->consumed++) {
        int i = g_batch->consumed;
        Track *t = g_batch->results[i];
        APP.import_done++;
        if (t) { lib_add_track(t); APP.last_imported = t; g_import_ok++; }
        else {
            char msg[256];
            const char *base = strrchr(g_batch->paths[i], '/');
            snprintf(msg, sizeof msg, "%s: %s", base ? base + 1 : g_batch->paths[i], g_batch->errs[i]);
            ui_toast(msg);
        }
        free(g_batch->paths[i]);
    }
    if (g_batch->consumed < g_batch->n) return;
    free(g_batch->paths);
    free(g_batch->results);
    free(g_batch->errs);
    free(g_batch);
    g_batch = NULL;
    start_batch();
    if (g_batch) return;
    APP.importing = false;
    if (g_import_ok == 1 && APP.last_imported) {
        ui_toast(T("Importada. Dale tu estilo en el Estudio"));
        app_open_studio(APP.last_imported);
    } else if (g_import_ok > 1) {
        char msg[64];
        snprintf(msg, sizeof msg, T("%d canciones importadas"), g_import_ok);
        ui_toast(msg);
        APP.lib_sort = 0;
        APP.lib_tab = LIB_SONGS;
        app_go(VIEW_LIBRARY);
    }
    g_import_ok = 0;
}

static void poll_dialog(void) {
    if (plat_dialog_poll() != DLG_DONE) return;
    DialogKind k = plat_dialog_kind();
    int n = plat_dialog_count();
    if (n > 0) {
        const char *paths[256];
        for (int i = 0; i < n && i < 256; i++) paths[i] = plat_dialog_path(i);
        char err[200] = "";
        switch (k) {
        case DLG_OPEN_AUDIO: app_import_paths(paths, n < 256 ? n : 256); break;
        case DLG_OPEN_IMAGE:
        case DLG_OPEN_LYRICS: studio_dialog_result(k, paths[0]); break;
        case DLG_SAVE_MP3:
        case DLG_SAVE_PACK:
            if (g_export_track && !g_export_track->deleted) {
                bool pack = k == DLG_SAVE_PACK;
                char dest[PATH_MAX_LEN];
                snprintf(dest, sizeof dest, "%s", paths[0]);
                const char *ext = pack ? ".surco" : ".mp3";
                size_t dl = strlen(dest), el = strlen(ext);
                if (dl < el || strcmp(dest + dl - el, ext)) strncat(dest, ext, sizeof dest - dl - 1);
                bool ok = pack ? lib_export_pack(g_export_track, dest, err, sizeof err) : lib_export_mp3(g_export_track, dest, err, sizeof err);
                ui_toast(ok ? (pack ? T("Paquete .surco exportado") : T("MP3 exportado con portada y letras")) : err);
            }
            break;
        }
    }
    plat_dialog_reset();
}

static void handle_drops(void) {
    if (!IsFileDropped()) return;
    FilePathList list = LoadDroppedFiles();
    const char *audio[256];
    int na = 0;
    for (unsigned i = 0; i < list.count; i++) {
        const char *p = list.paths[i];
        if (IsFileExtension(p, ".png;.jpg;.jpeg;.PNG;.JPG;.JPEG")) {
            if (APP.view == VIEW_STUDIO && APP.studio_track) studio_dialog_result(DLG_OPEN_IMAGE, p);
            else ui_toast(T("Para cambiar la portada, abre la canción en el Estudio"));
        } else if (IsFileExtension(p, ".lrc;.txt;.LRC;.TXT")) {
            if (APP.view == VIEW_STUDIO && APP.studio_track) studio_dialog_result(DLG_OPEN_LYRICS, p);
        } else if (na < 256) {
            audio[na++] = p;
        }
    }
    if (na) app_import_paths(audio, na);
    UnloadDroppedFiles(list);
}

void app_update(void) {
    poll_dialog();
    poll_imports();
    handle_drops();
    player_update();
    static const Track *warned;
    if (PL.cur && PL.cur != warned && !player_audio_ok()) {
        warned = PL.cur;
        ui_toast(T("No hay salida de audio disponible"));
    }
    APP.arrows_taken = APP.arrows_taken_next;
    APP.arrows_taken_next = false;
    app_shortcuts();
    theme_accent(PL.cur ? PL.cur->accent : TH.text2);
}

// ------------------------------------------------------------ shortcuts

static bool ctrl_down(void) { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }
static bool shift_down(void) { return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT); }
static bool kp(int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); }

void app_shortcuts(void) {
    bool c = ctrl_down();
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    if (IsKeyPressed(KEY_F1)) APP.help_open = !APP.help_open;
    if (c && IsKeyPressed(KEY_O)) app_request_import();
    if (c && IsKeyPressed(KEY_D)) app_set_dark(!APP.set.dark);
    if ((c && IsKeyPressed(KEY_F)) || (!UI.typing && IsKeyPressed(KEY_SLASH))) { APP.search_open = true; ui_focus(ui_id("search", 0)); return; }
    for (int v = 0; v < NAV_VIEWS; v++) if (c && IsKeyPressed(KEY_ONE + v)) app_go((ViewId)v);
    if (c && IsKeyPressed(KEY_E)) {
        Track *t = APP.view == VIEW_STUDIO && APP.studio_track ? APP.studio_track : PL.cur;
        if (t) app_export(t, shift_down());
        else ui_toast(T("Elige una canción para exportar"));
    }
    if (APP.view == VIEW_STUDIO && !APP.np_open && studio_shortcuts()) return;
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (APP.help_open) APP.help_open = false;
        else if (APP.settings_open) APP.settings_open = false;
        else if (UI.focus) { ui_unfocus(); APP.search_open = false; }
        else if (APP.search_open) APP.search_open = false;
        else if (APP.np_open) app_open_nowplaying(false);
        else if (APP.view == VIEW_ALBUM || APP.view == VIEW_ARTIST) app_back();
        return;
    }
    if (UI.typing) return;
    if (IsKeyPressed(KEY_SPACE)) player_toggle();
    bool browse = APP.arrows_taken && !APP.np_open;
    if (!c && !browse && kp(KEY_RIGHT)) player_seek(player_time() + 5);
    if (!c && !browse && kp(KEY_LEFT)) player_seek(player_time() - 5);
    if (c && IsKeyPressed(KEY_RIGHT)) player_next();
    if (c && IsKeyPressed(KEY_LEFT)) player_prev();
    if (kp(KEY_UP)) player_set_volume(PL.volume + 0.05f);
    if (kp(KEY_DOWN)) player_set_volume(PL.volume - 0.05f);
    if (!c && IsKeyPressed(KEY_L) && PL.cur) app_open_nowplaying(!APP.np_open);
    if (!c && IsKeyPressed(KEY_F) && PL.cur) app_toggle_fav(PL.cur);
    if (!c && IsKeyPressed(KEY_S)) { player_toggle_shuffle(); ui_toast(PL.shuffle ? T("Aleatorio activado") : T("Aleatorio desactivado")); }
    if (!c && IsKeyPressed(KEY_R)) {
        player_cycle_repeat();
        ui_toast(PL.repeat == REPEAT_OFF ? T("Repetir: no") : PL.repeat == REPEAT_ALL ? T("Repetir: todo") : T("Repetir: esta canción"));
    }
    if (!c && IsKeyPressed(KEY_M)) {
        PL.muted = !PL.muted;
        if (PL.loaded) SetMusicVolume(PL.music, PL.muted ? 0 : PL.volume * PL.volume);
    }
    if (!c && IsKeyPressed(KEY_T) && PL.cur) {
        int orig = lang_index(PL.cur->orig_lang);
        int cand = PL.show_lang;
        for (int i = 0; i <= MAX_LANGS; i++) {
            cand++;
            if (cand >= MAX_LANGS) { cand = -1; break; }
            if (cand != orig && (PL.cur->lang_mask & (1u << cand))) break;
        }
        PL.show_lang = cand;
        ui_toast(PL.show_lang < 0 ? T("Sin traducción") : LANGS[PL.show_lang].name);
    }
}
