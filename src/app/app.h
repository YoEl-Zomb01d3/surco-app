// Application state, actions and the contracts between shell, views and components.
#ifndef SURCO_APP_H
#define SURCO_APP_H

#include "art.h"
#include "i18n.h"
#include "library.h"
#include "platform.h"
#include "player.h"
#include "ui.h"

#include <strings.h>

typedef enum { VIEW_HOME, VIEW_LIBRARY, VIEW_ARTISTS, VIEW_STUDIO, VIEW_ALBUM, VIEW_ARTIST, VIEW_COUNT } ViewId;
#define NAV_VIEWS 4 // the first four views appear in the navigation

typedef enum { MOTION_FULL, MOTION_SIMPLE } Motion;
typedef enum { LIB_ALBUMS, LIB_SONGS, LIB_FAVS } LibTab;

typedef struct {
    bool dark;
    Motion motion;
    float volume;
    char lang[8]; // interface language; "" = follow the system
    int album_view; // AlbumView
} Settings;

typedef enum { ALBUMS_CAROUSEL, ALBUMS_GRID, ALBUM_VIEWS } AlbumView;

typedef struct {
    ViewId view, prev_view;
    float view_t;            // 0..1 since the last navigation
    float enter_t;           // seconds since the last navigation (staggered reveals)
    bool np_open;            // the Now Playing sheet
    float np_t;              // 0..1 sheet animation
    Track *studio_track;
    char search[128];
    int search_sel;
    bool search_open;
    LibTab lib_tab;
    int lib_sort;            // 0 recent, 1 A-Z, 2 artist, 3 most played
    char album_title[160], album_artist[160]; // album detail target
    char artist_sel[160];    // artist detail target
    bool help_open, settings_open;
    Settings set;
    int import_total, import_done;
    bool importing;
    bool frame_busy; // set by shell_frame: something will change without input
    Track *last_imported;
    bool want_quit;
    bool arrows_taken;       // a view uses ←/→ for browsing (previous frame)
    bool arrows_taken_next;
} App;

extern App APP;

// Layout of the current frame (computed by the shell).
typedef struct {
    Rectangle content;  // where views draw
    float top_h, bottom_h;
    float margin;       // horizontal page margin
} Layout;
extern Layout LAY;

// ---- actions (app.c)
void app_init(void);
void app_shutdown(void);
void app_update(void);          // imports, dialogs, drops, player, shortcuts
void app_go(ViewId v);
void app_back(void);
void app_open_studio(Track *t);
void app_open_album(const Album *al);
void app_open_artist(const char *artist);
void app_open_nowplaying(bool open);
void app_request_import(void);
void app_import_paths(const char **paths, int n);
void app_play_album(const Album *al, int idx);
void app_play_tracks(Track **list, int n, int idx);
void app_activate_album(const Album *al); // album → album view; single → play it
void app_delete_track(Track *t);
void app_export(Track *t, bool pack);
void app_toggle_fav(Track *t);
void app_set_motion(Motion m);
void app_set_dark(bool dark);
void app_set_lang(const char *code); // "" = automatic
void app_set_album_view(AlbumView v);
void settings_save(void);
const Album *app_current_album(void);
void app_shortcuts(void);

// Cached track queries (rebuilt only when the library or the parameters change).
typedef struct {
    Track **items;
    int count, cap;
    unsigned key;
    int version;
} TrackList;
TrackList *app_tracks(TrackList *cache, int sort, const char *filter, bool only_fav, const char *artist);

// ---- shell (shell.c)
void shell_frame(void);

// ---- views (views/*.c)
void view_home(Rectangle r);
void view_library(Rectangle r);
void view_artists(Rectangle r);
void view_artist(Rectangle r);
void view_album(Rectangle r);
void view_studio(Rectangle r);
void view_nowplaying(Rectangle r, float t);
void nowplaying_show_export(bool open); // the export menu (screenshots)
void studio_open(Track *t);
bool studio_save(void);
bool studio_shortcuts(void);
void studio_dialog_result(DialogKind kind, const char *path);

// ---- components (components.c)
float clampf(float v, float lo, float hi);
void fmt_time(float s, char *out, int cap);
void fmt_duration(float s, char *out, int cap); // "4 min", "1 h 12 min"
// Big uppercase headline with a numbered kicker ("01 — 43 CANCIONES"). Returns its height.
float comp_page_title(const char *title, const char *sub, Vector2 pos, float max_w);
// Numbered section heading with a rule to the right. Returns its height.
float comp_section(const char *title, int index, Vector2 pos, float w);
// Small uppercase label (mono), e.g. "SONANDO AHORA".
void comp_kicker(const char *s, Vector2 pos, float max_w, Color c);
float comp_track_row(Track *t, Rectangle r, int index, Track **list, int n, bool show_cover);
void comp_eq(Rectangle r, Color c, int bars);
void comp_wave(Track *t, Rectangle r, float progress, Color played, Color rest, bool seekable);
void comp_progress(Rectangle r, Track *t);   // seek bar with times
void comp_empty(Rectangle r, const char *title, const char *hint, bool import_button);
// Album/single card for grids. Returns true when clicked.
bool comp_album_card(const Album *al, Rectangle r);
// Coverflow carousel (animated mode). Returns the index activated, -1 otherwise.
typedef struct { float focus, target, drag_from, drag_focus; bool dragging, dragged; } Coverflow;
int comp_coverflow(Coverflow *cf, Rectangle r, Track **covers, int n, bool keys);
// Staggered fade-in of item i of a page (draw it first, then call this).
void comp_reveal(Rectangle r, int i);

#endif
