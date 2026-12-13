#include "platform.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#endif

static char g_data_dir[PATH_MAX_LEN];
static char g_assets_dir[PATH_MAX_LEN];

// raylib has this; declared here to avoid including raylib.h.
extern const char *GetApplicationDirectory(void);

const char *plat_data_dir(void) {
    if (g_data_dir[0]) return g_data_dir;
    const char *env = getenv("SURCO_HOME");
    if (env && *env) {
        snprintf(g_data_dir, sizeof g_data_dir, "%s", env);
    } else {
#ifdef _WIN32
        char base[PATH_MAX_LEN];
        win_appdata(base, sizeof base);
        snprintf(g_data_dir, sizeof g_data_dir, "%s\\Surco", base);
#else
        const char *xdg = getenv("XDG_DATA_HOME");
        if (xdg && *xdg) snprintf(g_data_dir, sizeof g_data_dir, "%s/surco", xdg);
        else snprintf(g_data_dir, sizeof g_data_dir, "%s/.local/share/surco", getenv("HOME") ? getenv("HOME") : ".");
#endif
    }
    plat_mkdirs(g_data_dir);
    return g_data_dir;
}

const char *plat_assets_dir(void) {
    if (g_assets_dir[0]) return g_assets_dir;
    const char *app = GetApplicationDirectory(); // ends with a separator
    const char *candidates[] = { "assets", "../share/surco/assets", "../assets", "../../assets" };
    for (size_t i = 0; i < sizeof candidates / sizeof *candidates; i++) {
        char p[PATH_MAX_LEN];
        snprintf(p, sizeof p, "%s%s", app, candidates[i]);
        char probe[PATH_MAX_LEN];
        snprintf(probe, sizeof probe, "%s/fonts/Inter-Medium.ttf", p);
        if (plat_file_exists(probe)) {
            snprintf(g_assets_dir, sizeof g_assets_dir, "%s", p);
            return g_assets_dir;
        }
    }
    snprintf(g_assets_dir, sizeof g_assets_dir, "assets");
    return g_assets_dir;
}

static FILE *open_file(const char *path, const char *mode) {
#ifdef _WIN32
    extern FILE *win_fopen(const char *path, const char *mode);
    return win_fopen(path, mode);
#else
    return fopen(path, mode);
#endif
}

bool plat_mkdirs(const char *path) {
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof tmp, "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return false;
    for (size_t i = 1; i <= len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\' || tmp[i] == '\0') {
            char c = tmp[i];
            tmp[i] = '\0';
            if (!(i == 2 && tmp[1] == ':')) { // skip "C:"
#ifdef _WIN32
                win_mkdir(tmp);
#else
                mkdir(tmp, 0755);
#endif
            }
            tmp[i] = c;
        }
    }
    return plat_dir_exists(path);
}

bool plat_file_exists(const char *path) {
    FILE *f = open_file(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

bool plat_dir_exists(const char *path) {
#ifdef _WIN32
    struct _stat st;
    return _stat(path, &st) == 0 && (st.st_mode & _S_IFDIR);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

long long plat_file_size(const char *path) {
    FILE *f = open_file(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long long s = ftell(f);
    fclose(f);
    return s;
}

unsigned char *plat_read_file(const char *path, size_t *size) {
    *size = 0;
    FILE *f = open_file(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long s = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (s < 0) { fclose(f); return NULL; }
    unsigned char *buf = malloc((size_t)s + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)s, f);
    fclose(f);
    buf[got] = 0;
    *size = got;
    return buf;
}

bool plat_write_file(const char *path, const void *data, size_t size) {
    char tmp[PATH_MAX_LEN + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = open_file(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { plat_remove_file(tmp); return false; }
    return plat_rename(tmp, path);
}

bool plat_copy_file(const char *src, const char *dst) {
    FILE *in = open_file(src, "rb");
    if (!in) return false;
    FILE *out = open_file(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[1 << 16];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

bool plat_remove_file(const char *path) { return remove(path) == 0; }

bool plat_remove_dir(const char *path) {
#ifdef _WIN32
    return _rmdir(path) == 0;
#else
    return rmdir(path) == 0;
#endif
}

bool plat_rename(const char *from, const char *to) {
#ifdef _WIN32
    return win_rename(from, to) == 0;
#else
    return rename(from, to) == 0;
#endif
}

void plat_random_id(char out[17]) {
    static unsigned long long state = 0;
    if (!state) {
        state = (unsigned long long)time(NULL) ^ ((unsigned long long)clock() << 32) ^ (unsigned long long)(size_t)&state;
#ifndef _WIN32
        FILE *f = fopen("/dev/urandom", "rb");
        if (f) { if (fread(&state, sizeof state, 1, f) != 1) state ^= 0x9E3779B97F4A7C15ULL; fclose(f); }
#endif
        if (!state) state = 0x9E3779B97F4A7C15ULL;
    }
    // xorshift64*
    state ^= state >> 12; state ^= state << 25; state ^= state >> 27;
    unsigned long long v = state * 0x2545F4914F6CDD1DULL;
    snprintf(out, 17, "%016llx", v);
}

void plat_system_language(char *out, size_t cap) {
    out[0] = 0;
#ifdef _WIN32
    win_system_language(out, cap);
#else
    // Same precedence as gettext: LANGUAGE (a list), LC_ALL, LC_MESSAGES, LANG.
    const char *vars[] = {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"};
    for (int i = 0; i < 4; i++) {
        const char *v = getenv(vars[i]);
        if (!v || !v[0] || !strcmp(v, "C") || !strncmp(v, "C.", 2) || !strcmp(v, "POSIX")) continue;
        size_t n = strcspn(v, ":");
        if (n >= cap) n = cap - 1;
        memcpy(out, v, n);
        out[n] = 0;
        return;
    }
#endif
}

void plat_sleep_ms(int ms) {
#ifdef _WIN32
    win_sleep_ms(ms);
#else
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
#endif
}

double plat_now(void) {
#ifdef _WIN32
    return (double)time(NULL);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + tv.tv_usec / 1e6;
#endif
}

void plat_open_folder(const char *path) {
#ifdef _WIN32
    win_open_folder(path);
#else
    pid_t pid = fork();
    if (pid == 0) {
        execlp("xdg-open", "xdg-open", path, (char *)NULL);
        _exit(127);
    }
#endif
}

typedef struct { void (*fn)(void *); void *arg; } ThreadArg;
#ifdef _WIN32
extern int win_thread_arg(unsigned long (__stdcall *fn)(void *), void *arg);
static unsigned long __stdcall thread_tramp(void *p) { ThreadArg a = *(ThreadArg *)p; free(p); a.fn(a.arg); return 0; }
#else
static void *thread_tramp(void *p) { ThreadArg a = *(ThreadArg *)p; free(p); a.fn(a.arg); return NULL; }
#endif

bool plat_thread(void (*fn)(void *), void *arg) {
    ThreadArg *a = malloc(sizeof *a);
    a->fn = fn;
    a->arg = arg;
#ifdef _WIN32
    if (!win_thread_arg(thread_tramp, a)) { free(a); return false; }
    return true;
#else
    pthread_t th;
    if (pthread_create(&th, NULL, thread_tramp, a) != 0) { free(a); return false; }
    pthread_detach(th);
    return true;
#endif
}

// ---------------------------------------------------------------- dialogs

#define DLG_MAX_PATHS 256
static atomic_int g_dlg_state = DLG_NONE;
static DialogKind g_dlg_kind;
static char g_dlg_suggested[PATH_MAX_LEN];
static char *g_dlg_paths[DLG_MAX_PATHS];
static int g_dlg_count;

static void dlg_add_path(const char *p) {
    size_t n = strlen(p);
    while (n && (p[n - 1] == '\n' || p[n - 1] == '\r')) n--;
    if (!n || g_dlg_count >= DLG_MAX_PATHS) return;
    char *s = malloc(n + 1);
    memcpy(s, p, n);
    s[n] = 0;
    g_dlg_paths[g_dlg_count++] = s;
}

#ifndef _WIN32
static bool have_program(const char *name) {
    const char *path = getenv("PATH");
    if (!path) return false;
    char buf[4096];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *tok = strtok(buf, ":"); tok; tok = strtok(NULL, ":")) {
        char p[PATH_MAX_LEN];
        snprintf(p, sizeof p, "%s/%s", tok, name);
        if (access(p, X_OK) == 0) return true;
    }
    return false;
}

// Single-quote a string for /bin/sh.
static void shell_quote(char *out, size_t cap, const char *s) {
    size_t o = 0;
    if (o < cap - 1) out[o++] = '\'';
    for (; *s && o + 5 < cap; s++) {
        if (*s == '\'') { memcpy(out + o, "'\\''", 4); o += 4; }
        else out[o++] = *s;
    }
    if (o < cap - 1) out[o++] = '\'';
    out[o] = 0;
}

static void *dlg_thread(void *arg) {
    (void)arg;
    bool kd = have_program("kdialog");
    bool zen = !kd && have_program("zenity");
    const char *home = getenv("HOME") ? getenv("HOME") : "/";
    char cmd[4096], q[PATH_MAX_LEN * 2], start[PATH_MAX_LEN];
    cmd[0] = 0;
    switch (g_dlg_kind) {
    case DLG_OPEN_AUDIO:
        shell_quote(q, sizeof q, home);
        if (kd) snprintf(cmd, sizeof cmd, "kdialog --title 'Importar música' --getopenfilename %s 'Música (*.mp3 *.surco *.MP3)' --multiple --separate-output", q);
        else if (zen) snprintf(cmd, sizeof cmd, "zenity --file-selection --title='Importar música' --multiple --separator='\n' --file-filter='Música | *.mp3 *.MP3 *.surco'");
        break;
    case DLG_OPEN_IMAGE:
        shell_quote(q, sizeof q, home);
        if (kd) snprintf(cmd, sizeof cmd, "kdialog --title 'Elegir portada' --getopenfilename %s 'Imágenes (*.jpg *.jpeg *.png *.JPG *.PNG)'", q);
        else if (zen) snprintf(cmd, sizeof cmd, "zenity --file-selection --title='Elegir portada' --file-filter='Imágenes | *.jpg *.jpeg *.png *.JPG *.PNG'");
        break;
    case DLG_OPEN_LYRICS:
        shell_quote(q, sizeof q, home);
        if (kd) snprintf(cmd, sizeof cmd, "kdialog --title 'Abrir letra' --getopenfilename %s 'Letras (*.lrc *.txt)'", q);
        else if (zen) snprintf(cmd, sizeof cmd, "zenity --file-selection --title='Abrir letra' --file-filter='Letras | *.lrc *.txt'");
        break;
    case DLG_SAVE_MP3:
    case DLG_SAVE_PACK: {
        const char *docs = getenv("XDG_MUSIC_DIR");
        snprintf(start, sizeof start, "%s/%s", docs && *docs ? docs : home, g_dlg_suggested);
        shell_quote(q, sizeof q, start);
        const char *flt = g_dlg_kind == DLG_SAVE_MP3 ? "MP3 (*.mp3)" : "Paquete Surco (*.surco)";
        if (kd) snprintf(cmd, sizeof cmd, "kdialog --title 'Exportar' --getsavefilename %s '%s'", q, flt);
        else if (zen) snprintf(cmd, sizeof cmd, "zenity --file-selection --save --confirm-overwrite --title='Exportar' --filename=%s", q);
        break;
    }
    }
    if (cmd[0]) {
        FILE *p = popen(cmd, "r");
        if (p) {
            char line[PATH_MAX_LEN * 2];
            while (fgets(line, sizeof line, p)) dlg_add_path(line);
            pclose(p);
        }
    } else {
        fprintf(stderr, "surco: no hay kdialog ni zenity; arrastra los archivos a la ventana.\n");
    }
    atomic_store(&g_dlg_state, DLG_DONE);
    return NULL;
}
#else
static unsigned long __stdcall dlg_thread_win(void *arg) {
    (void)arg;
    char out[PATH_MAX_LEN * 16];
    int n = 0;
    switch (g_dlg_kind) {
    case DLG_OPEN_AUDIO: n = win_file_dialog(0, "Música", "*.mp3;*.surco", NULL, out, sizeof out); break;
    case DLG_OPEN_IMAGE: n = win_file_dialog(0, "Imágenes", "*.jpg;*.jpeg;*.png", NULL, out, sizeof out); break;
    case DLG_OPEN_LYRICS: n = win_file_dialog(0, "Letras", "*.lrc;*.txt", NULL, out, sizeof out); break;
    case DLG_SAVE_MP3: n = win_file_dialog(1, "MP3", "*.mp3", g_dlg_suggested, out, sizeof out); break;
    case DLG_SAVE_PACK: n = win_file_dialog(1, "Paquete Surco", "*.surco", g_dlg_suggested, out, sizeof out); break;
    }
    // out holds n NUL-separated paths
    const char *s = out;
    for (int i = 0; i < n; i++) { dlg_add_path(s); s += strlen(s) + 1; }
    atomic_store(&g_dlg_state, DLG_DONE);
    return 0;
}
extern void win_start_thread(unsigned long (__stdcall *fn)(void *));
#endif

bool plat_dialog_start(DialogKind kind, const char *suggested) {
    if (atomic_load(&g_dlg_state) == DLG_RUNNING) return false;
    plat_dialog_reset();
    g_dlg_kind = kind;
    snprintf(g_dlg_suggested, sizeof g_dlg_suggested, "%s", suggested ? suggested : "");
    atomic_store(&g_dlg_state, DLG_RUNNING);
#ifdef _WIN32
    win_start_thread(dlg_thread_win);
#else
    pthread_t th;
    if (pthread_create(&th, NULL, dlg_thread, NULL) != 0) {
        atomic_store(&g_dlg_state, DLG_DONE);
        return false;
    }
    pthread_detach(th);
#endif
    return true;
}

DialogState plat_dialog_poll(void) { return (DialogState)atomic_load(&g_dlg_state); }
int plat_dialog_count(void) { return g_dlg_count; }
const char *plat_dialog_path(int i) { return (i >= 0 && i < g_dlg_count) ? g_dlg_paths[i] : NULL; }
DialogKind plat_dialog_kind(void) { return g_dlg_kind; }

void plat_dialog_reset(void) {
    if (atomic_load(&g_dlg_state) == DLG_RUNNING) return;
    for (int i = 0; i < g_dlg_count; i++) free(g_dlg_paths[i]);
    g_dlg_count = 0;
    atomic_store(&g_dlg_state, DLG_NONE);
}
