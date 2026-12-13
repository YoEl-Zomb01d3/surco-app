#include "player.h"
#include "platform.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

Player PL;

#define RING 4096
#define FFT_N 2048
static float g_ring[RING];
static volatile unsigned g_ring_pos;

static void audio_tap(void *buffer, unsigned int frames) {
    const float *s = buffer; // stereo float frames
    unsigned pos = g_ring_pos;
    for (unsigned i = 0; i < frames; i++) {
        g_ring[pos] = (s[i * 2] + s[i * 2 + 1]) * 0.5f;
        pos = (pos + 1) & (RING - 1);
    }
    g_ring_pos = pos;
}

void player_init(void) {
    memset(&PL, 0, sizeof PL);
    PL.volume = 0.8f;
    PL.show_lang = -1;
    InitAudioDevice();
}

static void unload(void) {
    if (PL.loaded) {
        DetachAudioStreamProcessor(PL.music.stream, audio_tap);
        StopMusicStream(PL.music);
        UnloadMusicStream(PL.music);
    }
    free(PL.data);
    PL.data = NULL;
    PL.loaded = false;
    PL.playing = false;
}

static void free_lyrics(void) {
    for (int i = 0; i < MAX_LANGS; i++) lyrics_free(&PL.lyrics[i]);
}

void player_shutdown(void) {
    unload();
    free_lyrics();
    free(PL.queue);
    free(PL.order);
    CloseAudioDevice();
}

void player_reload_lyrics(void) {
    free_lyrics();
    if (!PL.cur) return;
    for (int i = 0; i < MAX_LANGS; i++)
        if (PL.cur->lang_mask & (1u << i)) lib_load_lyrics(PL.cur, i, &PL.lyrics[i]);
    PL.lyrics_version++;
    // keep the chosen translation if the song has it
    if (PL.show_lang >= 0 && !(PL.cur->lang_mask & (1u << PL.show_lang))) PL.show_lang = -1;
    if (PL.show_lang < 0) {
        int es = lang_index("es"), orig = lang_index(PL.cur->orig_lang);
        if (es != orig && (PL.cur->lang_mask & (1u << es))) PL.show_lang = es;
    }
}

const Lyrics *player_lyrics(int lang) {
    if (lang < 0 || lang >= MAX_LANGS) return NULL;
    return &PL.lyrics[lang];
}

bool player_audio_ok(void) { return IsAudioDeviceReady(); }

static bool load(Track *t) {
    unload();
    // no output device at startup (none plugged in, or the sound server was down):
    // try again, it may be there now
    if (!IsAudioDeviceReady()) InitAudioDevice();
    PL.cur = t;
    PL.counted = false;
    memset(PL.bands, 0, sizeof PL.bands);
    char p[PATH_MAX_LEN];
    lib_path(t, "audio.mp3", p, sizeof p);
    size_t n;
    PL.data = plat_read_file(p, &n);
    if (!PL.data) return false;
    PL.music = LoadMusicStreamFromMemory(".mp3", PL.data, (int)n);
    if (!IsMusicValid(PL.music)) { free(PL.data); PL.data = NULL; return false; }
    if (!PL.music.stream.buffer) {
        // no audio device: the stream has no buffer, and several raylib calls would
        // touch it. The song stays selected (cover, lyrics, length) but is not loaded.
        UnloadMusicStream(PL.music);
        free(PL.data);
        PL.data = NULL;
        player_reload_lyrics();
        return false;
    }
    PL.music.looping = false;
    PL.loaded = true;
    SetMusicVolume(PL.music, PL.muted ? 0 : PL.volume * PL.volume);
    AttachAudioStreamProcessor(PL.music.stream, audio_tap);
    player_reload_lyrics();
    return true;
}

static void start(void) {
    if (!PL.loaded) return;
    PlayMusicStream(PL.music);
    PL.playing = true;
    PL.cur->last_played = plat_now();
}

static void build_order(int keep_first) {
    for (int i = 0; i < PL.qn; i++) PL.order[i] = i;
    if (!PL.shuffle) return;
    // Fisher-Yates, then move `keep_first` to the front
    for (int i = PL.qn - 1; i > 0; i--) {
        int j = GetRandomValue(0, i);
        int tmp = PL.order[i]; PL.order[i] = PL.order[j]; PL.order[j] = tmp;
    }
    for (int i = 0; i < PL.qn; i++)
        if (PL.order[i] == keep_first) { PL.order[i] = PL.order[0]; PL.order[0] = keep_first; break; }
}

void player_play_list(Track **list, int n, int start_i) {
    if (n <= 0) return;
    if (n > PL.qcap) {
        PL.qcap = n + 16;
        PL.queue = realloc(PL.queue, sizeof *PL.queue * (size_t)PL.qcap);
        PL.order = realloc(PL.order, sizeof *PL.order * (size_t)PL.qcap);
    }
    memcpy(PL.queue, list, sizeof *list * (size_t)n);
    PL.qn = n;
    build_order(start_i);
    PL.qpos = 0;
    if (!PL.shuffle) PL.qpos = start_i;
    if (load(PL.queue[PL.order[PL.qpos]])) start();
}

void player_play_track(Track *t) { player_play_list(&t, 1, 0); }

void player_toggle(void) {
    if (!PL.loaded) {
        if (PL.cur && load(PL.cur)) start();
        return;
    }
    if (PL.playing) { PauseMusicStream(PL.music); PL.playing = false; }
    else {
        if (!IsMusicStreamPlaying(PL.music)) PlayMusicStream(PL.music);
        ResumeMusicStream(PL.music);
        PL.playing = true;
    }
}

static void go(int pos) {
    PL.qpos = pos;
    if (load(PL.queue[PL.order[PL.qpos]])) start();
}

void player_next(void) {
    if (!PL.qn) return;
    if (PL.qpos + 1 < PL.qn) go(PL.qpos + 1);
    else if (PL.repeat == REPEAT_ALL) { if (PL.shuffle) build_order(-1); go(0); }
    else { player_seek(0); if (PL.playing) player_toggle(); }
}

void player_prev(void) {
    if (!PL.qn) return;
    if (player_time() > 3.0f || PL.qpos == 0) { player_seek(0); return; }
    go(PL.qpos - 1);
}

void player_seek(float s) {
    if (!PL.loaded) return;
    float len = player_length();
    if (s < 0) s = 0;
    if (s > len - 0.2f) s = len - 0.2f;
    if (!IsMusicStreamPlaying(PL.music)) { PlayMusicStream(PL.music); if (!PL.playing) PauseMusicStream(PL.music); }
    SeekMusicStream(PL.music, s);
}

float player_time(void) { return PL.loaded ? GetMusicTimePlayed(PL.music) : 0; }
float player_length(void) { return PL.loaded ? GetMusicTimeLength(PL.music) : (PL.cur ? PL.cur->duration : 0); }

void player_set_volume(float v) {
    PL.volume = v < 0 ? 0 : v > 1 ? 1 : v;
    PL.muted = false;
    if (PL.loaded) SetMusicVolume(PL.music, PL.volume * PL.volume);
}

void player_toggle_shuffle(void) {
    PL.shuffle = !PL.shuffle;
    if (!PL.qn) return;
    int cur = PL.order[PL.qpos];
    build_order(cur);
    if (PL.shuffle) PL.qpos = 0;
    else PL.qpos = cur;
}

void player_cycle_repeat(void) { PL.repeat = (RepeatMode)((PL.repeat + 1) % 3); }

void player_forget(Track *t) {
    if (PL.cur == t) { unload(); PL.cur = NULL; free_lyrics(); }
    int o = 0;
    int cur_idx = PL.qn ? PL.order[PL.qpos] : 0;
    for (int i = 0; i < PL.qn; i++) if (PL.queue[i] != t) PL.queue[o++] = PL.queue[i];
    if (o != PL.qn) {
        PL.qn = o;
        for (int i = 0; i < PL.qn; i++) PL.order[i] = i;
        PL.qpos = cur_idx < PL.qn ? cur_idx : 0;
    }
}

// ------------------------------------------------------------ spectrum

static void fft(float *re, float *im, int n) {
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = -2 * PI / len;
        float wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (int j = 0; j < len / 2; j++) {
                float ur = re[i + j], ui = im[i + j];
                float vr = re[i + j + len / 2] * cr - im[i + j + len / 2] * ci;
                float vi = re[i + j + len / 2] * ci + im[i + j + len / 2] * cr;
                re[i + j] = ur + vr; im[i + j] = ui + vi;
                re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi;
                float nr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = nr;
            }
        }
    }
}

static void analyze(float dt) {
    static float re[FFT_N], im[FFT_N];
    float target[BANDS] = {0};
    float lvl = 0;
    if (PL.playing) {
        unsigned pos = g_ring_pos;
        for (int i = 0; i < FFT_N; i++) {
            float s = g_ring[(pos - FFT_N + i) & (RING - 1)];
            float w = 0.5f - 0.5f * cosf(2 * PI * i / (FFT_N - 1));
            re[i] = s * w;
            im[i] = 0;
            lvl += s * s;
        }
        lvl = sqrtf(lvl / FFT_N);
        fft(re, im, FFT_N);
        float sr = PL.music.stream.sampleRate ? (float)PL.music.stream.sampleRate : 44100.0f;
        for (int b = 0; b < BANDS; b++) {
            float f0 = 40.0f * powf(16000.0f / 40.0f, (float)b / BANDS);
            float f1 = 40.0f * powf(16000.0f / 40.0f, (float)(b + 1) / BANDS);
            int k0 = (int)(f0 / sr * FFT_N), k1 = (int)(f1 / sr * FFT_N);
            if (k1 <= k0) k1 = k0 + 1;
            float m = 0;
            for (int k = k0; k < k1 && k < FFT_N / 2; k++) {
                float mag = sqrtf(re[k] * re[k] + im[k] * im[k]);
                if (mag > m) m = mag;
            }
            float db = 20 * log10f(m + 1e-6f);
            float v = (db + 10) / 50.0f; // roughly -10..40 dB
            target[b] = v < 0 ? 0 : v > 1 ? 1 : v;
        }
    }
    for (int b = 0; b < BANDS; b++) {
        float k = target[b] > PL.bands[b] ? 1 - expf(-30 * dt) : 1 - expf(-7 * dt);
        PL.bands[b] += (target[b] - PL.bands[b]) * k;
    }
    float kl = 1 - expf(-12 * dt);
    PL.level += (fminf(1, lvl * 3) - PL.level) * kl;
}

void player_update(void) {
    float dt = GetFrameTime();
    if (PL.loaded) {
        UpdateMusicStream(PL.music);
        if (PL.playing && !PL.counted && player_time() > fminf(30.0f, player_length() * 0.5f)) {
            PL.counted = true;
            PL.cur->plays++;
            lib_save_meta(PL.cur);
        }
        if (PL.playing && !IsMusicStreamPlaying(PL.music)) {
            if (PL.repeat == REPEAT_ONE) { PlayMusicStream(PL.music); }
            else player_next();
        }
    }
    analyze(dt);
}
