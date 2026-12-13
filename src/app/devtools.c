#include "devtools.h"
#include "app.h"
#include "id3.h"
#include "pack.h"
#include "rlgl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static enum { DEV_NONE, DEV_IMPORT, DEV_SELFTEST, DEV_SHOTS, DEV_ICON, DEV_BENCH } g_mode;
static char **g_args;
static int g_nargs;
static const char *g_shots_dir;

bool dev_parse(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--import")) { g_mode = DEV_IMPORT; g_args = argv + i + 1; g_nargs = argc - i - 1; break; }
        if (!strcmp(argv[i], "--selftest")) g_mode = DEV_SELFTEST;
        if (!strcmp(argv[i], "--bench")) g_mode = DEV_BENCH;
        if (!strcmp(argv[i], "--shots") && i + 1 < argc) { g_mode = DEV_SHOTS; g_shots_dir = argv[++i]; }
        if (!strcmp(argv[i], "--icon") && i + 1 < argc) { g_mode = DEV_ICON; g_shots_dir = argv[++i]; }
    }
    return g_mode != DEV_NONE;
}

bool dev_hidden(void) { return g_mode != DEV_NONE; }
bool dev_active(void) { return g_mode != DEV_NONE; }

// ------------------------------------------------------------ import

static int run_import(void) {
    int ok = 0;
    for (int i = 0; i < g_nargs; i++) {
        char err[200];
        Track *t = lib_import(g_args[i], err, sizeof err);
        if (t && !lib_is_pack(g_args[i])) lib_add_track(t);
        if (t) { ok++; printf("OK   %s -> %s (%s)\n", g_args[i], t->title, t->id); }
        else printf("FAIL %s: %s\n", g_args[i], err);
    }
    return ok == g_nargs ? 0 : 1;
}

// ------------------------------------------------------------ selftest

static int g_fail;
#define CHECK(cond, ...) do { if (!(cond)) { g_fail++; printf("  FALLA: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void write_raw_pack(const char *path, const char *name) {
    FILE *f = fopen(path, "wb");
    unsigned char h[16] = {'S', 'U', 'R', 'C', 'O', 'P', 'K', '1', 1, 0, 0, 0, 1, 0, 0, 0};
    fwrite(h, 1, 16, f);
    unsigned short nl = (unsigned short)strlen(name);
    fwrite(&nl, 2, 1, f);
    fwrite(name, 1, nl, f);
    unsigned size = 4;
    fwrite(&size, 4, 1, f);
    fwrite("evil", 1, 4, f);
    fclose(f);
}

static int run_selftest(void) {
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof tmp, "%s/selftest", plat_data_dir());
    plat_mkdirs(tmp);
    int initial = LIB.count;
    printf("Autoprueba sobre %d canciones\n", initial);

    // lyrics round trip
    Lyrics l = {0};
    lyrics_parse(&l, "[ar:Test]\n[00:01.50]Hola\n[00:03.25][00:10.00]Coro\nsin tiempo\n");
    CHECK(l.count == 4, "LRC: se esperaban 4 líneas, hay %d", l.count);
    char *s = lyrics_to_lrc(&l);
    Lyrics l2 = {0};
    lyrics_parse(&l2, s);
    CHECK(l2.count == l.count, "LRC ida y vuelta");
    CHECK(lyrics_line_at(&l, 3.3f) >= 0, "línea activa");
    free(s);
    lyrics_free(&l);
    lyrics_free(&l2);

    // hostile packages are rejected
    const char *bad[] = {"../evil.ini", "/etc/passwd", "lyrics/../../x.lrc", "lyrics/xx.lrc", "audio.exe"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        char p[PATH_MAX_LEN], d[PATH_MAX_LEN], err[160];
        snprintf(p, sizeof p, "%s/bad%zu.surco", tmp, i);
        snprintf(d, sizeof d, "%s/bad%zu", tmp, i);
        write_raw_pack(p, bad[i]);
        CHECK(!pack_read(p, d, err, sizeof err), "paquete con '%s' debió rechazarse", bad[i]);
    }

    char (*ids)[17] = malloc(sizeof *ids * (size_t)(initial + 1));
    for (int i = 0; i < initial; i++) memcpy(ids[i], LIB.items[i]->id, 17);
    for (int i = 0; i < initial; i++) {
        Track *t = lib_get(ids[i]);
        if (!t) { CHECK(0, "canción %s desapareció", ids[i]); continue; }
        printf("- %s — %s\n", lib_display_artist(t), lib_display_title(t));
        char mp3[PATH_MAX_LEN], pk[PATH_MAX_LEN], err[200];
        snprintf(mp3, sizeof mp3, "%s/%s.mp3", tmp, t->id);
        snprintf(pk, sizeof pk, "%s/%s.surco", tmp, t->id);
        double t0 = GetTime();
        CHECK(lib_export_mp3(t, mp3, err, sizeof err), "exportar mp3: %s", err);
        double t1 = GetTime();
        CHECK(lib_export_pack(t, pk, err, sizeof err), "exportar paquete: %s", err);
        double t2 = GetTime();
        printf("  exportar mp3 %.0f ms, paquete %.0f ms\n", (t1 - t0) * 1000, (t2 - t1) * 1000);

        size_t n;
        unsigned char *d = plat_read_file(mp3, &n);
        Id3Info info;
        CHECK(d && id3_read(d, n, &info), "leer ID3 del mp3 exportado");
        if (d) {
            CHECK(!strcmp(info.title, t->title), "título '%s' != '%s'", info.title, t->title);
            CHECK(!strcmp(info.artist, t->artist), "artista");
            CHECK(info.pic && info.pic_size > 1000, "portada embebida");
            int nl = 0;
            for (int k = 0; k < MAX_LANGS; k++) if (t->lang_mask & (1u << k)) nl++;
            CHECK(info.uslt_count == nl, "letras: %d de %d", info.uslt_count, nl);
            id3_free(&info);
            free(d);
        }
        char id[17];
        CHECK(pack_peek_id(pk, id) && !strcmp(id, t->id), "id del paquete");

        // re-import the MP3 as a new song and compare
        Track *c = lib_import(mp3, err, sizeof err);
        CHECK(c != NULL, "reimportar mp3: %s", err);
        if (c) {
            lib_add_track(c);
            CHECK(!strcmp(c->title, t->title), "reimport título");
            CHECK(c->disc == t->disc && c->finish == t->finish, "reimport estilo de disco");
            CHECK(c->lang_mask == t->lang_mask, "reimport idiomas %x vs %x", c->lang_mask, t->lang_mask);
            CHECK(!strcmp(c->orig_lang, t->orig_lang), "reimport idioma original");
            int orig = lang_index(t->orig_lang);
            if (orig >= 0 && (t->lang_mask & (1u << orig))) {
                Lyrics a, b;
                lib_load_lyrics(t, orig, &a);
                lib_load_lyrics(c, orig, &b);
                CHECK(a.count == b.count, "líneas de letra %d vs %d", a.count, b.count);
                CHECK(lyrics_synced(&a) == lyrics_synced(&b), "sincronización conservada");
                lyrics_free(&a);
                lyrics_free(&b);
            }
            lib_delete(c);
        }
        // re-import the package over the original (same id → replaces it)
        int before = LIB.count;
        Track *p = lib_import(pk, err, sizeof err);
        CHECK(p != NULL, "reimportar paquete: %s", err);
        CHECK(LIB.count == before, "el paquete reemplaza y no duplica (%d vs %d)", LIB.count, before);
        if (p) CHECK(!strcmp(p->id, id), "mismo id");
        plat_remove_file(mp3);
        plat_remove_file(pk);
    }
    free(ids);
    printf(g_fail ? "AUTOPRUEBA: %d FALLAS\n" : "AUTOPRUEBA OK\n", g_fail);
    return g_fail ? 1 : 0;
}

// ------------------------------------------------------------ screenshots

static RenderTexture2D g_rt;

static void render(int frames) {
    for (int i = 0; i < frames; i++) {
        PollInputEvents();
        art_prepare();
        art_set_target(g_rt.texture.width, g_rt.texture.height, 1);
        BeginTextureMode(g_rt);
        shell_frame();
        EndTextureMode();
        if (i == 0) lib_thumbs_flush();
    }
}

static void shot(const char *name) {
    Image img = LoadImageFromTexture(g_rt.texture);
    ImageFlipVertical(&img);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8); // what the screen shows (no alpha)
    char p[PATH_MAX_LEN];
    snprintf(p, sizeof p, "%s/%s.png", g_shots_dir, name);
    ExportImage(img, p);
    UnloadImage(img);
    printf("captura %s\n", p);
}

static Track *track_with_lyrics(void) {
    Track *best = NULL;
    int bestn = -1;
    for (int i = 0; i < LIB.count; i++) {
        int n = 0;
        for (int k = 0; k < MAX_LANGS; k++) if (LIB.items[i]->lang_mask & (1u << k)) n++;
        if (n > bestn) { bestn = n; best = LIB.items[i]; }
    }
    return best;
}

static void shots_at(int w, int h, const char *prefix) {
    char name[64];
#define SHOT(n) do { snprintf(name, sizeof name, "%s%s", prefix, n); shot(name); } while (0)
    g_rt = LoadRenderTexture(w, h);
    SetWindowSize(w, h);
    UI.dt_override = 1.0f / 60;
    render(2);
    Track *lt = track_with_lyrics();
    app_go(VIEW_HOME);
    render(40);
    SHOT("01-inicio");
    if (!LIB.count) { UnloadRenderTexture(g_rt); return; }
    app_go(VIEW_LIBRARY);
    APP.lib_tab = LIB_ALBUMS;
    render(40);
    SHOT("02-biblioteca-albumes");
    app_set_album_view(ALBUMS_GRID);
    render(40);
    SHOT("02b-biblioteca-cuadricula");
    app_set_album_view(ALBUMS_CAROUSEL);
    APP.lib_tab = LIB_SONGS;
    render(30);
    SHOT("03-biblioteca-canciones");
    Album *all;
    int na = lib_albums(&all);
    for (int i = 0; i < na; i++)
        if (all[i].count > 1) { app_open_album(&all[i]); break; }
    render(50);
    SHOT("04-album");
    app_go(VIEW_ARTISTS);
    render(30);
    SHOT("05-artistas");
    if (lt) {
        player_play_track(lt);
        PL.muted = true;
        if (PL.loaded) SetMusicVolume(PL.music, 0);
        player_seek(lt->duration * 0.35f);
        app_go(VIEW_HOME);
        render(40);
        SHOT("06-inicio-sonando");
        app_open_nowplaying(true);
        render(70);
        SHOT("07-reproduciendo");
        nowplaying_show_export(true);
        render(6);
        SHOT("07b-exportar");
        nowplaying_show_export(false);
        app_open_nowplaying(false);
        render(30);
        app_open_studio(lt);
        render(30);
        SHOT("08-estudio");
        APP.settings_open = true;
        render(20);
        SHOT("09-ajustes");
        APP.settings_open = false;
        app_set_motion(MOTION_SIMPLE);
        app_go(VIEW_HOME);
        render(20);
        SHOT("10-inicio-simple");
        app_open_nowplaying(true);
        render(20);
        SHOT("11-reproduciendo-simple");
        app_open_nowplaying(false);
        app_set_motion(MOTION_FULL);
        app_set_dark(false);
        app_go(VIEW_LIBRARY);
        render(30);
        SHOT("12-claro-biblioteca");
        app_set_dark(true);
        // the interface in other languages
        const char *langs[] = {"en", "zh", "ja", "de"};
        for (int i = 0; i < 4; i++) {
            char n[32];
            i18n_set(langs[i]);
            app_go(VIEW_HOME);
            render(30);
            snprintf(n, sizeof n, "13-%s-inicio", langs[i]);
            SHOT(n);
            app_open_studio(lt);
            render(30);
            snprintf(n, sizeof n, "14-%s-estudio", langs[i]);
            SHOT(n);
        }
        i18n_set("es");
    }
    UnloadRenderTexture(g_rt);
#undef SHOT
}

static int run_shots(void) {
    plat_mkdirs(g_shots_dir);
    PL.volume = 0;
    PL.muted = true;
    i18n_set("es");
    app_set_motion(MOTION_FULL); // the scratch library may have been left in simple mode
    shots_at(1360, 860, "");
    shots_at(390, 844, "m-");
    return 0;
}

// App icon: coral tile with a black record and a lemon label.
// glFinish from the GL loader bundled in raylib: waits until the GPU is done.
extern void (*glad_glFinish)(void);

// Milliseconds per frame of each screen (offscreen, 1360x860): CPU alone, and
// CPU + GPU (waiting for the GPU to finish every frame).
static double bench_view(const char *name, int frames) {
    glad_glFinish();
    double t0 = GetTime();
    render(frames);
    glad_glFinish();
    double cpu = (GetTime() - t0) * 1000.0 / frames;
    t0 = GetTime();
    for (int i = 0; i < frames / 4; i++) { render(1); glad_glFinish(); }
    double total = (GetTime() - t0) * 1000.0 / (frames / 4);
    printf("  %-26s %6.2f ms/cuadro con GPU  (%5.0f fps posibles)\n", name, total, 1000.0 / total);
    (void)cpu;
    return total;
}

static int run_bench(void) {
    PL.volume = 0;
    PL.muted = true;
    i18n_set("es");
    g_rt = LoadRenderTexture(1360, 860);
    SetWindowSize(1360, 860);
    UI.dt_override = 1.0f / 60;
    render(30);
    lib_thumbs_flush();
    printf("Rendimiento con %d canciones (tiempo por cuadro, CPU + GPU):\n", LIB.count);
    const int F = 240;
    app_go(VIEW_HOME); render(60); bench_view("Inicio", F);
    app_go(VIEW_LIBRARY); APP.lib_tab = LIB_ALBUMS; render(60); bench_view("Biblioteca · álbumes", F);
    APP.lib_tab = LIB_SONGS; render(30); bench_view("Biblioteca · canciones", F);
    app_go(VIEW_ARTISTS); render(30); bench_view("Artistas", F);
    Track *lt = track_with_lyrics();
    if (lt) {
        player_play_track(lt);
        if (PL.loaded) SetMusicVolume(PL.music, 0);
        app_open_nowplaying(true); render(80); bench_view("Reproduciendo (girando)", F);
        app_open_nowplaying(false); render(30);
        app_open_studio(lt); render(40); bench_view("Estudio", F);
        player_toggle();
    }
    UnloadRenderTexture(g_rt);
    return 0;
}

static int run_icon(void) {
    plat_mkdirs(g_shots_dir);
    const int sizes[] = {16, 24, 32, 48, 64, 128, 256, 512};
    for (size_t k = 0; k < sizeof sizes / sizeof *sizes; k++) {
        int s = sizes[k], ss = s * 4; // supersample
        RenderTexture2D rt = LoadRenderTexture(ss, ss);
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        ui_rrect((Rectangle){0, 0, (float)ss, (float)ss}, ss * 0.23f, (Color){24, 24, 26, 255});
        Vector2 c = {ss * 0.5f, ss * 0.5f};
        float R = ss * 0.36f;
        DrawCircleV(c, R, C_BLACK);
        if (s >= 48) for (float r = R * 0.45f; r < R * 0.95f; r += R * 0.09f) DrawRing(c, r, r + ss * 0.004f, 0, 360, 96, (Color){255, 255, 255, 40});
        DrawRing(c, R * 0.55f, R * 0.95f, 30, 60, 32, (Color){255, 255, 255, 46});
        DrawRing(c, R * 0.55f, R * 0.95f, 210, 240, 32, (Color){255, 255, 255, 46});
        DrawCircleV(c, R * 0.36f, (Color){242, 242, 240, 255});
        DrawCircleV(c, R * 0.06f, (Color){24, 24, 26, 255});
        EndTextureMode();
        Image img = LoadImageFromTexture(rt.texture);
        ImageFlipVertical(&img);
        ImageResize(&img, s, s);
        char p[PATH_MAX_LEN];
        snprintf(p, sizeof p, "%s/icon-%d.png", g_shots_dir, s);
        ExportImage(img, p);
        UnloadImage(img);
        UnloadRenderTexture(rt);
    }
    printf("iconos en %s\n", g_shots_dir);
    return 0;
}

int dev_run(void) {
    switch (g_mode) {
    case DEV_IMPORT: return run_import();
    case DEV_SELFTEST: return run_selftest();
    case DEV_SHOTS: return run_shots();
    case DEV_ICON: return run_icon();
    case DEV_BENCH: return run_bench();
    default: return 0;
    }
}
