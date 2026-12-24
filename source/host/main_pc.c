/* main_pc.c - headless PC test: run N frames with a pad script, write pictures,
 * sound and a hash line per checkpoint.
 *   game rom frames outdir [--script f] [--shot n,n,..] [--wav] [--savetest n] [--load f] */
#include "host.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "genesis_stage.h"
#include "genesis_runtime.h"
#include "rb_state.h"
#include "video/genesis_vdp_fast_api.h"
#ifndef __arm__
#include <pthread.h>
#include <semaphore.h>
static sem_t lines_sem;
static void lines_wake(void) { sem_post(&lines_sem); }
static void *lines_main(void *a) { for (;;) { sem_wait(&lines_sem); gvdp_lines_run(); } return a; }
#endif
extern uint32_t gvdp_lines_waits;

void host_log(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); }
void host_fatal(const char *m) { fprintf(stderr, "FATAL %s\n", m); exit(3); }

typedef struct { int frame; uint16_t pad; int len; } Ev;
static Ev ev[4096]; static int evn;
static void ppm(const char *dir, int f)
{
    char p[512]; snprintf(p, sizeof p, "%s/f%06d.ppm", dir, f);
    FILE *o = fopen(p, "wb"); if (!o) return;
    fprintf(o, "P6 %d %d 255\n", host_width, host_height);
    for (int y = 0; y < host_height; y++) for (int x = 0; x < host_width; x++) {
        uint16_t c = host_pixels[y * HOST_ROW_STRIDE + x];
        uint8_t b[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3) };
        fwrite(b, 1, 3, o);
    }
    fclose(o);
}
static uint64_t pix_hash = 1;
int main(int c, char **v)
{
    if (c < 4) return 1;
    int frames = atoi(v[2]), wav = 0, savetest = -1; const char *dir = v[3], *shots = "", *load = NULL;
    for (int i = 4; i < c; i++) {
        if (!strcmp(v[i], "--shot")) shots = v[++i];
        else if (!strcmp(v[i], "--wav")) wav = 1;
        else if (!strcmp(v[i], "--savetest")) savetest = atoi(v[++i]);
#ifndef __arm__
        else if (!strcmp(v[i], "--thread")) {
            pthread_t t; sem_init(&lines_sem, 0, 0); gvdp_lines_wake = lines_wake; gvdp_lines_worker = 1;
            pthread_create(&t, NULL, lines_main, NULL);
        }
#endif
        else if (!strcmp(v[i], "--load")) load = v[++i];
        else if (!strcmp(v[i], "--script")) {
            FILE *s = fopen(v[++i], "r"); unsigned pad; Ev e;
            while (s && fscanf(s, "%d %x %d", &e.frame, &pad, &e.len) == 3) { e.pad = (uint16_t)pad; ev[evn++] = e; }
            if (s) fclose(s);
        }
    }
    static uint8_t rom[0x400000]; FILE *r = fopen(v[1], "rb"); if (!r) return 1;
    size_t n = fread(rom, 1, sizeof rom, r); fclose(r);
    host_pixels = calloc(HOST_ROW_STRIDE * HOST_MAX_ROWS, 2);
    int e = host_init(rom, n); if (e) { fprintf(stderr, "init error %d\n", e); return 2; }
    FILE *w = NULL; char p[512];
    if (wav) { snprintf(p, sizeof p, "%s/audio.raw", dir); w = fopen(p, "wb"); }
    static int16_t a[HOST_AUDIO_MAX * 2]; size_t atotal = 0;
    static uint8_t *st; size_t stn = 0; uint64_t want = 0; int replayed = 0;
    if (load) {
        FILE *l = fopen(load, "rb"); st = malloc(1 << 24); stn = l ? fread(st, 1, 1 << 24, l) : 0; if (l) fclose(l);
        fprintf(stderr, "LOAD %d\n", host_state_read(st, stn));
    }
    for (int f = 0; f < frames; f++) {
        uint16_t pad = 0;
        for (int i = 0; i < evn; i++) if (f >= ev[i].frame && f < ev[i].frame + ev[i].len) pad |= ev[i].pad;
        if (f == savetest && !replayed) {
            size_t cap = host_state_size(); st = malloc(cap); stn = host_state_write(st, cap);
            fprintf(stderr, "SAVE %zu of %zu bytes at %d\n", stn, cap, f);
            snprintf(p, sizeof p, "%s/state.bin", dir); FILE *o = fopen(p, "wb"); fwrite(st, 1, stn, o); fclose(o);
        }
        host_frame(pad);
        for (int y = 0; y < host_height; y++) for (int x = 0; x < host_width; x++) pix_hash = (pix_hash ^ host_pixels[y * HOST_ROW_STRIDE + x]) * 0x100000001B3ull;
        size_t k = host_audio_render(a); atotal += k; if (w) fwrite(a, 4, k, w);
        if (savetest >= 0 && f == savetest + 300) {      /* same inputs from the state must end the same */
            GenesisRbDigest d; genesis_rb_digest(&d);
            if (!replayed) {
                want = d.master; replayed = 1;
                fprintf(stderr, "RELOAD %d\n", host_state_read(st, stn)); f = savetest - 1; continue;
            }
            fprintf(stderr, "SAVETEST %s\n", want == d.master ? "OK" : "DIFFERENT"); savetest = -1;
        }
        for (const char *q = shots; *q; ) { if (atoi(q) == f) ppm(dir, f); q = strchr(q, ','); if (!q) break; q++; }
        if (f % 600 == 599) { GenesisRbDigest d; genesis_rb_digest(&d); printf("f=%d ram=%08x vdp=%08x all=%016llx mode=%02X\n", f, genesis_rb_fold32(d.part[GENESIS_RB_PART_RAM]), genesis_rb_fold32(d.part[GENESIS_RB_PART_VDP]), (unsigned long long)d.master, glue_peek8(0xFFF600)); }
    }
    if (w) fclose(w);
    fprintf(stderr, "picture %016llx, %u waits\n", (unsigned long long)pix_hash, gvdp_lines_waits);
    fprintf(stderr, "audio frames %zu (%.2f per frame)\n", atotal, (double)atotal / frames);
    genesis_stage_report(stderr, (uint32_t)frames);
    return 0;
}
