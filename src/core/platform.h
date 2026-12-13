// Platform helpers: paths, files, native dialogs. No raylib types here.
#ifndef SURCO_PLATFORM_H
#define SURCO_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>

#define PATH_MAX_LEN 1024

// Root folder for the user's library (SURCO_HOME overrides it).
const char *plat_data_dir(void);
// Folder with fonts and images shipped with the app.
const char *plat_assets_dir(void);

bool plat_mkdirs(const char *path);
bool plat_file_exists(const char *path);
bool plat_dir_exists(const char *path);
long long plat_file_size(const char *path);
bool plat_copy_file(const char *src, const char *dst);
bool plat_write_file(const char *path, const void *data, size_t size);
// Returns malloc'd buffer (caller frees) or NULL.
unsigned char *plat_read_file(const char *path, size_t *size);
bool plat_remove_file(const char *path);
bool plat_remove_dir(const char *path); // empty dir only
bool plat_rename(const char *from, const char *to);
void plat_random_id(char out[17]);
double plat_now(void); // seconds since epoch
void plat_sleep_ms(int ms);
// The user's language as the OS reports it, e.g. "es_MX" or "zh-CN" ("" if unknown).
void plat_system_language(char *out, size_t cap);
void plat_open_folder(const char *path);
// Runs fn(arg) on a detached thread.
bool plat_thread(void (*fn)(void *), void *arg);

// Native dialogs run on a worker thread; poll for the result.
typedef enum { DLG_NONE, DLG_RUNNING, DLG_DONE } DialogState;
typedef enum { DLG_OPEN_AUDIO, DLG_OPEN_IMAGE, DLG_SAVE_MP3, DLG_SAVE_PACK, DLG_OPEN_LYRICS } DialogKind;
// Starts a dialog. `suggested` is the default file name for save dialogs.
bool plat_dialog_start(DialogKind kind, const char *suggested);
DialogState plat_dialog_poll(void);
// After DLG_DONE: number of chosen paths (0 = cancelled) and each path.
int plat_dialog_count(void);
const char *plat_dialog_path(int i);
DialogKind plat_dialog_kind(void);
void plat_dialog_reset(void);

#ifdef _WIN32
// Implemented in platform_win.c (keeps windows.h away from raylib).
int win_file_dialog(int save, const char *filter_desc, const char *filter_spec, const char *suggested,
                    char *out, int out_len);
void win_appdata(char *out, int out_len);
void win_open_folder(const char *path);
int win_mkdir(const char *path);
int win_rename(const char *from, const char *to);
void win_sleep_ms(int ms);
void win_system_language(char *out, size_t cap);
#endif

#endif
