// Surco — local music player. Entry point: window, subsystems and the frame loop.
#include "app.h"
#include "devtools.h"

#include <stdio.h>

// Polls the OS and reports whether anything the interface reacts to happened.
// Nothing is drawn meanwhile, so the GPU is idle too (on Wayland, waiting with
// frames still being presented would wake up on every compositor callback).
static bool input_arrived(void) {
    PollInputEvents();
    Vector2 d = GetMouseDelta(), w = GetMouseWheelMoveV();
    if (d.x != 0 || d.y != 0 || w.x != 0 || w.y != 0) return true;
    for (int b = 0; b < 3; b++) if (IsMouseButtonPressed(b) || IsMouseButtonReleased(b)) return true;
    for (int k = 32; k <= 348; k++) if (IsKeyPressed(k) || IsKeyReleased(k)) return true;
    static bool focused = true;
    bool f = IsWindowFocused();
    bool focus_changed = f != focused;
    focused = f;
    return focus_changed || IsWindowResized() || IsFileDropped();
}

int main(int argc, char **argv) {
    bool dev = dev_parse(argc, argv);
    unsigned flags = FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI;
    if (dev_hidden()) flags |= FLAG_WINDOW_HIDDEN;
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_ERROR);
    InitWindow(1360, 860, "Surco");
    SetWindowMinSize(360, 560);
    SetExitKey(KEY_NULL);
    // match the display: 120/144 Hz screens get 120/144 fps, vsync paces the rest
    int hz = GetMonitorRefreshRate(GetCurrentMonitor());
    if (hz < 30 || hz > 360) hz = 60;
    SetTargetFPS(hz);
    if (!text_init()) {
        fprintf(stderr, "surco: faltan las fuentes en %s/fonts\n", plat_assets_dir());
        CloseWindow();
        return 1;
    }
    art_init();
    player_init();
    lib_load_all();
    app_init();
    Image icon = LoadImage(TextFormat("%s/icon.png", plat_assets_dir()));
    if (icon.data) { SetWindowIcon(icon); UnloadImage(icon); }

    if (dev) {
        int code = dev_run();
        player_shutdown();
        art_shutdown();
        text_shutdown();
        CloseWindow();
        return code;
    }
    // files passed on the command line ("Open with", double click on .surco)
    const char *files[64];
    int nf = 0;
    for (int i = 1; i < argc && nf < 64; i++)
        if (argv[i][0] != '-' && FileExists(argv[i])) files[nf++] = argv[i];
    if (nf) app_import_paths(files, nf);

    // Frames are drawn only while something changes. When nothing moves, nothing
    // plays and no work is pending, the loop blocks until the next input event:
    // an idle Surco uses no CPU or GPU, and input still wakes it instantly.
    int quiet = 0;
    while (!WindowShouldClose() && !APP.want_quit) {
        art_prepare();
        art_set_target(GetRenderWidth(), GetRenderHeight(), GetScreenWidth() > 0 ? (float)GetRenderWidth() / GetScreenWidth() : 1); // off-screen renders must happen outside BeginDrawing
        BeginDrawing();
        shell_frame();
        quiet = APP.frame_busy ? 0 : quiet + 1;
        // simple mode while music plays: only a progress bar moves, 30 fps is plenty
        SetTargetFPS(UI.reduced && PL.playing && !UI.busy ? 30 : hz);
        EndDrawing();
        // a few extra frames let hover states settle, then sleep until input
        if (quiet > 3) {
            while (!WindowShouldClose() && !input_arrived()) plat_sleep_ms(8);
            quiet = 0;
        }
    }
    app_shutdown();
    player_shutdown();
    art_shutdown();
    text_shutdown();
    CloseWindow();
    return 0;
}
