/* main_3ds.c - the recompiled game on a New 3DS: picture, sound, buttons and the
 * Save/Load touch screen. The ROM is read from sdmc:/3ds/<game>/ .
 * The panel follows the other ports (project files ports/touch-panel). */
#include <3ds.h>
#include <citro2d.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "host.h"
#include "genesis_stage.h"
#include "video/genesis_vdp_fast_api.h"

u32 __stacksize__ = 256 * 1024;
enum { P_UP = 1, P_DOWN = 2, P_LEFT = 4, P_RIGHT = 8, P_B = 0x10, P_C = 0x20, P_A = 0x40, P_START = 0x80 };

static char s_dir[64];
static FILE *s_log;
void host_log(const char *fmt, ...)
{
    if (!s_log) return;
    va_list a; va_start(a, fmt); vfprintf(s_log, fmt, a); va_end(a);
    fputc('\n', s_log); fflush(s_log);
}

/* ---- sound: a thread on the New 3DS's third core ----------------------------
 * The game thread queues timed sound chip writes; this thread turns each closed
 * frame of them into samples. The playing speed is steered by a few tenths of a
 * percent so the queue stays about 4 frames deep. */
#define BUFS 12
#define BASE_RATE 32654.0f               /* samples a game frame makes x the screen's 59.83 Hz */
static ndspWaveBuf s_wave[BUFS];
static int16_t *s_wave_mem;
static LightEvent s_wake;
static Thread s_thread;
static volatile bool s_quit;
static bool s_ndsp;
static volatile u32 s_dry;               /* times the sound ran out */
static volatile u64 s_snd_ticks, s_snd_worst, s_snd_frames;

static void wake(void) { LightEvent_Signal(&s_wake); }
static void ndsp_wake(void *u) { (void)u; wake(); }

static void sound_render_one(int *next)
{
    static int16_t scrap[HOST_AUDIO_MAX * 2];
    static bool started;
    ndspWaveBuf *w = &s_wave[*next];
    bool ok = s_ndsp && (w->status == NDSP_WBUF_DONE || w->status == NDSP_WBUF_FREE);
    int16_t *out = ok ? w->data_pcm16 : scrap;
    u64 t = svcGetSystemTick();
    size_t n = host_audio_render(out);
    t = svcGetSystemTick() - t;
    s_snd_ticks += t; s_snd_frames++;
    if (t > s_snd_worst) s_snd_worst = t;
    if (!ok || !n) return;
    int queued = 0;
    for (int i = 0; i < BUFS; i++) queued += s_wave[i].status == NDSP_WBUF_QUEUED || s_wave[i].status == NDSP_WBUF_PLAYING;
    if (!queued) {                       /* start, or after a stall: lead with silence */
        if (started) s_dry++;
        started = true;
        static int16_t *quiet;
        static ndspWaveBuf qw;
        if (!quiet) { quiet = linearAlloc(4 * 1700); memset(quiet, 0, 4 * 1700); DSP_FlushDataCache(quiet, 4 * 1700); }
        if (qw.status == NDSP_WBUF_DONE || qw.status == NDSP_WBUF_FREE) {
            memset(&qw, 0, sizeof qw); qw.data_pcm16 = quiet; qw.nsamples = 1637;
            ndspChnWaveBufAdd(0, &qw);
        }
    }
    int off = queued - 4;
    ndspChnSetRate(0, BASE_RATE * (1.0f + 0.0015f * (off > 3 ? 3 : off < -3 ? -3 : off)));
    DSP_FlushDataCache(out, n * 4);
    w->nsamples = n;
    ndspChnWaveBufAdd(0, w);
    *next = (*next + 1) % BUFS;
}
static void sound_main(void *arg)
{
    (void)arg;
    int next = 0;
    while (!s_quit) {
        while (host_audio_pending() && !s_quit) sound_render_one(&next);
        LightEvent_Wait(&s_wake);
    }
}
static void sound_start(void)
{
    LightEvent_Init(&s_wake, RESET_ONESHOT);
    s_wave_mem = linearAlloc(BUFS * HOST_AUDIO_MAX * 4);
    s_ndsp = s_wave_mem && R_SUCCEEDED(ndspInit());
    if (!s_ndsp) host_log("no sound: ndspInit failed (dspfirm.cdc missing?)");
    else {
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnReset(0);
        ndspChnSetInterp(0, NDSP_INTERP_POLYPHASE);
        ndspChnSetRate(0, BASE_RATE);
        ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
        float mix[12] = { 1.0f, 1.0f };
        ndspChnSetMix(0, mix);
        for (int i = 0; i < BUFS; i++) {
            s_wave[i].data_pcm16 = s_wave_mem + i * HOST_AUDIO_MAX * 2;
            s_wave[i].status = NDSP_WBUF_DONE;
        }
        ndspSetCallback(ndsp_wake, NULL);
    }
    host_audio_frame_closed = wake;
    int core = 2;
    s_thread = threadCreate(sound_main, NULL, 64 * 1024, 0x19, 2, false);
    if (!s_thread) {
        APT_SetAppCpuTimeLimit(80);
        core = 1;
        s_thread = threadCreate(sound_main, NULL, 64 * 1024, 0x18, 1, false);
    }
    if (!s_thread) { core = 0; s_thread = threadCreate(sound_main, NULL, 64 * 1024, 0x2F, 0, false); }
    host_log("sound thread on core %d: %s", core, s_thread ? "ok" : "FAILED");
}
static int sound_depth(void)             /* frames made but not yet heard */
{
    int n = (int)host_audio_pending();
    for (int i = 0; i < BUFS; i++) n += s_wave[i].status == NDSP_WBUF_QUEUED || s_wave[i].status == NDSP_WBUF_PLAYING;
    return n;
}
static void sound_idle(void)             /* until every closed frame is rendered */
{
    while (s_thread && host_audio_pending()) { wake(); svcSleepThread(500000); }
}

/* ---- picture: lines are painted on the third core while the game runs ----------- */
static LightEvent s_paint_wake;
static Thread s_painter;
static void *volatile s_flush;           /* what the painter wrote, to flush from its own core */
static volatile u32 s_flush_size;
static volatile u64 s_paint_ticks;
static volatile bool s_paint_idle;
static void paint_wake(void) { if (s_paint_idle) LightEvent_Signal(&s_paint_wake); }
static void paint_pause(void) { svcSleepThread(20000); }
static int paint_busy(void) { return host_audio_pending() >= 2; }   /* the sound shares this core and is behind */
static void paint_main(void *arg)
{
    (void)arg;
    while (!s_quit) {
        s_paint_idle = true; __sync_synchronize();
        if ((gvdp_lines_done == gvdp_lines_added || paint_busy()) && !s_flush && !s_quit) LightEvent_Wait(&s_paint_wake);
        s_paint_idle = false;
        u64 t = svcGetSystemTick();
        gvdp_lines_run();
        s_paint_ticks += svcGetSystemTick() - t;
        if (s_flush) { GSPGPU_FlushDataCache(s_flush, s_flush_size); __sync_synchronize(); s_flush = NULL; }
    }
}
static void paint_start(void)            /* above the sound (0x18 is the highest allowed), which has four frames in hand */
{
    LightEvent_Init(&s_paint_wake, RESET_ONESHOT);
    s_painter = threadCreate(paint_main, NULL, 32 * 1024, 0x18, 2, false);
    if (s_painter) { gvdp_lines_wake = paint_wake; gvdp_lines_pause = paint_pause; gvdp_lines_clock = svcGetSystemTick; gvdp_lines_busy = paint_busy; gvdp_lines_worker = 1; }
    host_log("picture thread on core 2: %s", s_painter ? "ok" : "no, drawing on the game's core");
}

/* ---- speed lines in the log: SD writes are slow, so not on the game's core ------- */
static char s_report[256];
static LightEvent s_report_wake;
static Thread s_reporter;
static volatile u32 s_report_frames;
static void report_main(void *arg)
{
    (void)arg;
    for (;;) {
        LightEvent_Wait(&s_report_wake);
        if (s_quit) return;
        host_log("%s", s_report);
        genesis_stage_report(s_log, s_report_frames);
        if (s_log) fflush(s_log);
    }
}
static void report_start(void)
{
    LightEvent_Init(&s_report_wake, RESET_ONESHOT);
    s_reporter = threadCreate(report_main, NULL, 32 * 1024, 0x3A, 2, false);
}

/* ---- settings and slots ----------------------------------------------------- */
enum { SIZE_PIXEL, SIZE_TV, SIZE_FULL, SIZE_COUNT };
static const char *const k_size[SIZE_COUNT] = { "Original size", "TV shape", "Full screen" };
static int s_size, s_slot;
enum { SLOT_EMPTY, SLOT_SAVED, SLOT_OLD };
static int s_slot_state[3];

static void settings(bool save)
{
    char p[96]; snprintf(p, sizeof p, "%s/settings.txt", s_dir);
    FILE *f = fopen(p, save ? "w" : "r");
    if (!f) return;
    int a, b;
    if (save) fprintf(f, "size %d slot %d\n", s_size, s_slot);
    else if (fscanf(f, "size %d slot %d", &a, &b) == 2 && a >= 0 && a < SIZE_COUNT && b >= 0 && b < 3) { s_size = a; s_slot = b; }
    fclose(f);
}
static void slot_path(char *o, size_t n, int i, const char *ext) { snprintf(o, n, "%s/state%d.%s", s_dir, i + 1, ext); }
static void check_slots(void)
{
    for (int i = 0; i < 3; i++) {
        char p[96], h[64]; slot_path(p, sizeof p, i, "bin");
        FILE *f = fopen(p, "rb");
        s_slot_state[i] = !f ? SLOT_EMPTY : fread(h, 1, sizeof h, f) == sizeof h && host_state_is_ours(h) ? SLOT_SAVED : SLOT_OLD;
        if (f) fclose(f);
    }
}

/* ---- touch screen ------------------------------------------------------------ */
static C2D_TextBuf s_text;
static C3D_RenderTarget *s_top, *s_bottom;
static char s_note[64];
static int s_note_left;
static void say(const char *s) { snprintf(s_note, sizeof s_note, "%s", s); s_note_left = 150; }

static void text(const char *s, float x, float y, float size, u32 color, bool centred)
{
    C2D_Text t;
    C2D_TextParse(&t, s_text, s);
    C2D_TextOptimize(&t);
    if (centred) { float w, h; C2D_TextGetDimensions(&t, size, size, &w, &h); x -= w / 2; y -= h / 2; }
    C2D_DrawText(&t, C2D_WithColor, x + 1, y + 1, 0.5f, size, size, C2D_Color32(0, 0, 0, 160));
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, size, size, color);
}
typedef struct { float x, y, w, h; } Box;
static const Box b_save = { 8, 48, 149, 112 }, b_load = { 163, 48, 149, 112 };
static const Box b_slot[3] = { { 8, 170, 98, 60 }, { 111, 170, 98, 60 }, { 214, 170, 98, 60 } };
static u32 shade(u32 rgb, float k)
{
    int r = (rgb >> 16 & 255) * k, g = (rgb >> 8 & 255) * k, b = (rgb & 255) * k;
    return C2D_Color32(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b, 255);
}
static void button(Box b, u32 rgb, const char *label, float size, bool down)
{
    float k = down ? 0.7f : 1.0f;
    u32 top = shade(rgb, 1.12f * k), low = shade(rgb, 0.78f * k);
    C2D_DrawRectangle(b.x, b.y, 0, b.w, b.h, top, top, low, low);
    C2D_DrawRectSolid(b.x, b.y, 0, b.w, 1, shade(rgb, 1.4f * k));
    C2D_DrawRectSolid(b.x, b.y + b.h - 2, 0, b.w, 2, shade(rgb, 0.55f * k));
    text(label, b.x + b.w / 2, b.y + b.h / 2, size, C2D_Color32(255, 255, 255, 255), true);
}
static bool inside(Box b, touchPosition t) { return t.px >= b.x && t.px < b.x + b.w && t.py >= b.y && t.py < b.y + b.h; }

#define YELLOW C2D_Color32(0xff, 0xd8, 0x30, 255)
#define WHITE  C2D_Color32(255, 255, 255, 255)
static void draw_title(void)
{
    char s[80]; snprintf(s, sizeof s, "%s %s", k_game_title, PORT_VERSION);
    u32 a = shade(k_panel_rgb, 1.0f), z = shade(k_panel_rgb, 0.3f);
    C2D_DrawRectangle(0, 0, 0, 320, 240, a, a, z, z);
    text(s, 8, 4, 0.62f, YELLOW, false);
}
static void draw_panel(touchPosition t, bool on)
{
    draw_title();
    text(s_note_left ? s_note : "SELECT: screen size   HOME: quit", 8, 26, 0.46f,
         s_note_left ? WHITE : C2D_Color32(0xc0, 0xc8, 0xe0, 255), false);
    button(b_save, 0x4aa43a, "Save", 0.75f, on && inside(b_save, t));
    button(b_load, 0x2f9cbc, "Load", 0.75f, on && inside(b_load, t));
    for (int i = 0; i < 3; i++) {
        static const char *const what[] = { "empty", "saved", "old" };
        char s[32]; snprintf(s, sizeof s, "Slot %d: %s", i + 1, what[s_slot_state[i]]);
        button(b_slot[i], i == s_slot ? 0xc8921e : 0x3c4058, s, 0.48f, on && inside(b_slot[i], t));
    }
}

static void do_save(void)
{
    char p[96], tmp[96];
    slot_path(p, sizeof p, s_slot, "bin"); slot_path(tmp, sizeof tmp, s_slot, "tmp");
    sound_idle();
    size_t cap = host_state_size(), n = 0;
    void *b = malloc(cap);
    bool ok = b && (n = host_state_write(b, cap)) != 0;
    if (ok) {                            /* the old save stays until the new one is complete */
        FILE *f = fopen(tmp, "wb");
        ok = f && fwrite(b, 1, n, f) == n;
        if (f && fclose(f)) ok = false;
        if (ok) { remove(p); ok = rename(tmp, p) == 0; }
    }
    free(b);
    host_log("save slot %d: %s, %u bytes", s_slot + 1, ok ? "ok" : "FAILED", (unsigned)n);
    say(ok ? "Saved." : "Could not save. Is the SD card full?");
    check_slots();
}
static void do_load(void)
{
    if (s_slot_state[s_slot] == SLOT_EMPTY) { say("This slot is empty."); return; }
    if (s_slot_state[s_slot] == SLOT_OLD) { say("Made by another version, can't load."); return; }
    char p[96]; slot_path(p, sizeof p, s_slot, "bin");
    FILE *f = fopen(p, "rb");
    void *b = NULL; size_t n = 0;
    if (f) {
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        b = malloc(n);
        if (b && fread(b, 1, n, f) != n) n = 0;
        fclose(f);
    }
    sound_idle();
    bool ok = b && n && host_state_read(b, n);
    free(b);
    host_log("load slot %d: %s", s_slot + 1, ok ? "ok" : "FAILED");
    say(ok ? "Loaded." : "This save is damaged.");
}

/* ---- buttons ------------------------------------------------------------------ */
static uint16_t read_pad(void)
{
    u32 k = hidKeysHeld();
    uint16_t p = 0;
    circlePosition c; hidCircleRead(&c);
    if (k & KEY_DLEFT)  p |= P_LEFT;  else if (k & KEY_DRIGHT) p |= P_RIGHT;
    if (k & KEY_DUP)    p |= P_UP;    else if (k & KEY_DDOWN)  p |= P_DOWN;
    if (!p) {                            /* up/down need a clearer push, so running stays running */
        if (c.dx < -45) p |= P_LEFT; else if (c.dx > 45) p |= P_RIGHT;
        if (c.dy > 75) p |= P_UP; else if (c.dy < -75) p |= P_DOWN;
    }
    if (k & KEY_B) p |= P_B;
    if (k & KEY_A) p |= P_C;
    if (k & (KEY_Y | KEY_X)) p |= P_A;
    if (k & KEY_START) p |= P_START;
    return p;
}

/* ---- messages that stop the game ------------------------------------------------ */
static void stop_screen(const char *const *lines, int n)
{
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(s_text);
        C2D_TargetClear(s_top, C2D_Color32(0, 0, 0, 255));
        C2D_TargetClear(s_bottom, C2D_Color32(0, 0, 0, 255));
        C2D_SceneBegin(s_bottom);
        draw_title();
        for (int i = 0; i < n; i++) text(lines[i], 10, 50 + 22 * i, 0.46f, WHITE, false);
        text("START: quit", 10, 210, 0.5f, WHITE, false);
        C3D_FrameEnd(0);
    }
}
static void shut_down(void)
{
    s_quit = true;
    if (s_thread) { wake(); threadJoin(s_thread, 2000000000ull); }
    if (s_painter) { paint_wake(); threadJoin(s_painter, 2000000000ull); }
    if (s_reporter) { LightEvent_Signal(&s_report_wake); threadJoin(s_reporter, 2000000000ull); }
    if (s_ndsp) { ndspSetCallback(NULL, NULL); ndspChnWaveBufClear(0); ndspExit(); s_ndsp = false; }
    if (s_log) fclose(s_log);
    s_log = NULL;
    C2D_Fini(); C3D_Fini(); gfxExit();
}
void host_fatal(const char *msg)
{
    host_log("[fatal] %s", msg);
    char l[64]; snprintf(l, sizeof l, "%.60s", msg);
    char w[96]; snprintf(w, sizeof w, "Please send %s/log.txt", s_dir + 5);
    const char *const lines[] = { "The game stopped:", l, w };
    static bool in_frame; (void)in_frame;
    stop_screen(lines, 3);
    shut_down();
    exit(1);
}

/* ---- ROM ----------------------------------------------------------------------- */
static uint8_t s_rom[0x400000];
static bool find_rom(char *found, size_t cap)
{
    found[0] = 0;
    DIR *d = opendir(s_dir);
    if (!d) return false;
    bool ok = false;
    for (struct dirent *e; !ok && (e = readdir(d)); ) {
        const char *x = strrchr(e->d_name, '.');
        if (e->d_name[0] == '.' || !x || (strcasecmp(x, ".bin") && strcasecmp(x, ".md") && strcasecmp(x, ".gen"))) continue;
        if (!strncmp(e->d_name, "state", 5)) continue;
        char p[340]; snprintf(p, sizeof p, "%s/%s", s_dir, e->d_name);
        FILE *f = fopen(p, "rb");
        size_t n = f ? fread(s_rom, 1, sizeof s_rom, f) : 0;
        if (f) fclose(f);
        int r = host_init(s_rom, n);
        host_log("%s: %u bytes, %s", e->d_name, (unsigned)n, r == 0 ? "ok" : r == HOST_ERR_SIZE ? "wrong size" : "wrong version");
        snprintf(found, cap, "%.40s: %s", e->d_name, r ? "a different version" : "ok");
        ok = r == 0;
    }
    closedir(d);
    return ok;
}

/* ---- main ------------------------------------------------------------------------ */
#define MS(t) ((double)(t) / CPU_TICKS_PER_MSEC)
int main(void)
{
    osSetSpeedupEnable(true);
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    s_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    s_text = C2D_TextBufNew(1024);
    snprintf(s_dir, sizeof s_dir, "sdmc:/3ds/%s", k_game_id);
    mkdir("sdmc:/3ds", 0777); mkdir(s_dir, 0777);
    char p[96]; snprintf(p, sizeof p, "%s/log.txt", s_dir);
    s_log = fopen(p, "w");
    if (s_log) stderr = s_log;           /* the engine's own messages */
    bool n3ds = false; APT_CheckNew3DS(&n3ds);
    host_log("%s (%s), New 3DS: %d", k_game_title, k_game_build, n3ds);

    char found[80];
    if (!find_rom(found, sizeof found)) {
        char dir[80]; snprintf(dir, sizeof dir, "%s/", s_dir + 5);
        const char *const lines[] = { "Your own ROM is needed:", k_game_need, "Put the .bin or .md file on the SD card in", dir,
                                      found[0] ? found : "No ROM file was found there." };
        stop_screen(lines, 5);
        shut_down();
        return 0;
    }
    settings(false);
    check_slots();

    /* Two picture buffers: the GPU may still be copying the last one. */
    uint16_t *pix[2]; C3D_Tex tex[2], big;
    bool have_big = false, ok = true;
    for (int i = 0; i < 2; i++) {
        pix[i] = linearAlloc(HOST_ROW_STRIDE * 512 * 2);
        ok = ok && pix[i] && C3D_TexInitVRAM(&tex[i], 512, 256, GPU_RGB565);
        if (pix[i]) memset(pix[i], 0, HOST_ROW_STRIDE * 512 * 2);
    }
    if (!ok) host_fatal("no memory for the picture");
    host_pixels = pix[0];
    sound_start();
    paint_start();
    report_start();

    int cur = 0;
    double one = 0;                      /* ms for one game frame and its picture, recent average */
    u32 last = C3D_FrameCounter(0), shown = 0, late = 0, skipped = 0, report = 600, total = 0, dry0 = 0;
    u64 busy = 0, worst = 0, snd0 = 0, sndn0 = 0, paint0 = 0, wait0 = 0, waits0 = 0, loop = 0, begun = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        touchPosition t; hidTouchRead(&t);
        if (down & KEY_TOUCH) {
            if (inside(b_save, t)) do_save();
            else if (inside(b_load, t)) do_load();
            else for (int i = 0; i < 3; i++) if (inside(b_slot[i], t) && s_slot != i) { s_slot = i; settings(true); }
            if (inside(b_save, t) || inside(b_load, t)) last = C3D_FrameCounter(0) - 1;
        }
        if (down & (KEY_SELECT | KEY_L | KEY_R)) {
            s_size = (s_size + ((down & KEY_L) ? SIZE_COUNT - 1 : 1)) % SIZE_COUNT;
            say(k_size[s_size]); settings(true);
        }
        if (s_note_left) s_note_left--;

        /* one game frame per screen refresh; after a hitch catch up without drawing */
        u32 now = C3D_FrameCounter(0), steps = now - last;
        last = now;
        if (steps > 1 && shown) late++;
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;
        /* Catching up means two game frames for one picture. When one of each
         * fits in a refresh, going on without the lost time is what gets back
         * to 60 pictures; otherwise every late picture makes the next one late.
         * The sound's reserve covers it, and is refilled by a catch-up. */
        if (steps > 1 && one < 16.4 && (!s_ndsp || sound_depth() >= 3)) steps = 1;
        uint16_t pad = read_pad();
        cur ^= 1;
        u64 t0 = svcGetSystemTick(), undrawn = 0;
        while (steps--) {
            host_pixels = steps ? NULL : pix[cur];
            if (steps) skipped++;
            host_frame(pad);
            if (steps) undrawn = svcGetSystemTick() - t0;
        }
        u64 spent = svcGetSystemTick() - t0;
        busy += spent;
        if (spent > worst) worst = spent;

        bool tall = host_height > 256;   /* Sonic 2's split screen draws 448 lines */
        if (tall && !have_big) have_big = C3D_TexInitVRAM(&big, 512, 512, GPU_RGB565);
        if (tall && !have_big) tall = false;
        C3D_Tex *tx = tall ? &big : &tex[cur];
        const u32 rows = tall ? 512 : 256;
        GSPGPU_FlushDataCache(pix[cur], HOST_ROW_STRIDE * 2 * rows);
        if (s_painter) { s_flush_size = HOST_ROW_STRIDE * 2 * rows; __sync_synchronize(); s_flush = pix[cur]; paint_wake(); }

        if (begun) {
            u64 l = svcGetSystemTick() - begun;
            loop += l;
            one += (MS(l - undrawn) - one) / 8;
        }
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        begun = svcGetSystemTick();
        while (s_flush) paint_pause();
        C3D_SyncDisplayTransfer((u32 *)pix[cur], GX_BUFFER_DIM(512, rows), (u32 *)tx->data, GX_BUFFER_DIM(512, rows),
            GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_RAW_COPY(0) |
            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) |
            GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
        C2D_TextBufClear(s_text);
        C2D_TargetClear(s_top, C2D_Color32(0, 0, 0, 255));
        C2D_SceneBegin(s_top);
        const Tex3DS_SubTexture sub = { (u16)host_width, (u16)host_height, 0.0f, 1.0f,
                                        host_width / 512.0f, 1.0f - host_height / (float)rows };
        float w = s_size == SIZE_PIXEL ? 320 : s_size == SIZE_TV ? 342 : 400, h = s_size == SIZE_PIXEL ? 224 : 240;
        bool exact = s_size == SIZE_PIXEL && host_width == 320 && !tall;
        C3D_TexSetFilter(tx, exact ? GPU_NEAREST : GPU_LINEAR, exact ? GPU_NEAREST : GPU_LINEAR);
        C2D_DrawImageAt((C2D_Image){ tx, &sub }, (400 - w) / 2, (240 - h) / 2, 0.5f, NULL, w / host_width, h / host_height);
        C2D_TargetClear(s_bottom, C2D_Color32(0, 0, 0, 255));   /* the depth buffer too */
        C2D_SceneBegin(s_bottom);
        draw_panel(t, (hidKeysHeld() & KEY_TOUCH) != 0);
        C3D_FrameEnd(0);

        if (++shown == report) {         /* after 10 s, then every 20 s */
            u64 sn = s_snd_frames - sndn0, st = s_snd_ticks - snd0;
            total += shown;
            snprintf(s_report, sizeof s_report, "[%lu] game %.2f ms avg (%.2f waiting, %.1f times), whole loop %.2f, %.2f worst of 16.7; picture %.2f avg; sound %.2f avg, %.2f worst; %lu late, %lu not drawn, %lu sound gaps",
                     total, MS(busy) / report, MS(gvdp_lines_waited - wait0) / report, (double)(gvdp_lines_waits - waits0) / report, MS(loop) / report, MS(worst), MS(s_paint_ticks - paint0) / report, sn ? MS(st) / sn : 0.0, MS(s_snd_worst), late, skipped, s_dry - dry0);
            s_report_frames = total;
            LightEvent_Signal(&s_report_wake);
            snd0 = s_snd_ticks; sndn0 = s_snd_frames; dry0 = s_dry; paint0 = s_paint_ticks; wait0 = gvdp_lines_waited; waits0 = gvdp_lines_waits; loop = 0; s_snd_worst = 0;
            busy = worst = 0; late = skipped = 0; shown = 1; report = 1200;
        }
    }
    shut_down();
    return 0;
}
