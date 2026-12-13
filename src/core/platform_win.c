// Windows-only helpers. Kept apart so windows.h never meets raylib.h.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <wchar.h>

static void to_wide(const char *s, wchar_t *out, int cap) {
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}
static void to_utf8(const wchar_t *s, char *out, int cap) {
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL);
}

FILE *win_fopen(const char *path, const char *mode) {
    wchar_t wp[1024], wm[16];
    to_wide(path, wp, 1024);
    to_wide(mode, wm, 16);
    return _wfopen(wp, wm);
}

int win_mkdir(const char *path) {
    wchar_t wp[1024];
    to_wide(path, wp, 1024);
    return CreateDirectoryW(wp, NULL) ? 0 : -1;
}

int win_rename(const char *from, const char *to) {
    wchar_t a[1024], b[1024];
    to_wide(from, a, 1024);
    to_wide(to, b, 1024);
    return MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

void win_appdata(char *out, int out_len) {
    wchar_t buf[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, buf) == S_OK) to_utf8(buf, out, out_len);
    else snprintf(out, out_len, ".");
}

void win_open_folder(const char *path) {
    wchar_t wp[1024];
    to_wide(path, wp, 1024);
    ShellExecuteW(NULL, L"open", wp, NULL, NULL, SW_SHOWNORMAL);
}

void win_start_thread(unsigned long (__stdcall *fn)(void *)) {
    HANDLE h = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)fn, NULL, 0, NULL);
    if (h) CloseHandle(h);
}

int win_thread_arg(unsigned long (__stdcall *fn)(void *), void *arg) {
    HANDLE h = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)fn, arg, 0, NULL);
    if (!h) return 0;
    CloseHandle(h);
    return 1;
}

// Returns how many paths were written to `out`, NUL separated.
int win_file_dialog(int save, const char *filter_desc, const char *filter_spec, const char *suggested,
                    char *out, int out_len) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    wchar_t filter[512] = {0};
    wchar_t desc[128], spec[128];
    to_wide(filter_desc, desc, 128);
    to_wide(filter_spec, spec, 128);
    int n = swprintf(filter, 510, L"%ls (%ls)", desc, spec);
    filter[n] = 0;
    wcscpy(filter + n + 1, spec);
    size_t sl = wcslen(spec);
    filter[n + 1 + sl] = 0;
    filter[n + 2 + sl] = 0;

    static wchar_t file[32768];
    file[0] = 0;
    if (suggested && *suggested) to_wide(suggested, file, 32768);

    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof ofn;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = file;
    ofn.nMaxFile = 32768;
    int count = 0;
    if (save) {
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_EXPLORER | OFN_NOCHANGEDIR;
        const wchar_t *dot = wcsrchr(spec, L'.');
        ofn.lpstrDefExt = dot ? dot + 1 : NULL;
        if (GetSaveFileNameW(&ofn)) { to_utf8(file, out, out_len); count = 1; }
    } else {
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) {
            // Either one full path, or a folder followed by file names.
            const wchar_t *dir = file;
            const wchar_t *p = dir + wcslen(dir) + 1;
            int used = 0;
            if (!*p) {
                to_utf8(dir, out, out_len);
                count = 1;
            } else {
                while (*p && used < out_len - 1024) {
                    wchar_t full[2048];
                    swprintf(full, 2048, L"%ls\\%ls", dir, p);
                    to_utf8(full, out + used, out_len - used);
                    used += (int)strlen(out + used) + 1;
                    count++;
                    p += wcslen(p) + 1;
                }
            }
        }
    }
    CoUninitialize();
    return count;
}
#endif

void win_sleep_ms(int ms) { Sleep((DWORD)ms); }

void win_system_language(char *out, size_t cap) {
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 0) // e.g. "es-MX"
        WideCharToMultiByte(CP_UTF8, 0, name, -1, out, (int)cap, NULL, NULL);
}
