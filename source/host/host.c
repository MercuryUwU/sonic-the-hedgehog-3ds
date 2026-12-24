/* host.c - runs the recompiled game on the engine's machine, without SDL. */
#include "host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "glue.h"
#include "game_spec.h"
#include "sim_step.h"
#include "rb_state.h"
#include "genesis_stage.h"
#include "genesis_runtime.h"
#include "video/genesis_machine.h"
#include "video/genesis_vdp_fast_api.h"
#include "audio/mixer.h"
#include "audio/event_queue.h"
#include "audio/ym2612.h"
#include "audio/sn76489.h"

uint16_t *host_pixels;
int host_width = 320, host_height = 224;
void (*host_audio_frame_closed)(void);

/* ---- picture ------------------------------------------------------------- */
static uint32_t s_pal_src[GVDP_TOTAL_PALETTE];
static uint16_t s_pal565[256];

static void row_argb(void *user, int line, const uint32_t *argb, int width)
{
    (void)user; (void)line; (void)argb; (void)width;   /* the indexed sink takes every row */
}
static void row_indexed(void *user, int line, const uint8_t *idx, int width, const uint32_t *pal)
{
    (void)user;
    host_width = width;
    host_height = line + 1;
    if (!host_pixels || line >= HOST_MAX_ROWS) return;
    if (memcmp(s_pal_src, pal, sizeof s_pal_src)) {
        memcpy(s_pal_src, pal, sizeof s_pal_src);
        for (int i = 0; i < GVDP_TOTAL_PALETTE; i++) {
            uint32_t c = pal[i];
            s_pal565[i] = (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x1F));
        }
    }
    uint16_t *o = host_pixels + (size_t)line * HOST_ROW_STRIDE;
    const uint16_t *t = s_pal565;
    int x = 0;
    for (; x + 8 <= width; x += 8, idx += 8, o += 8) {
        o[0] = t[idx[0]]; o[1] = t[idx[1]]; o[2] = t[idx[2]]; o[3] = t[idx[3]];
        o[4] = t[idx[4]]; o[5] = t[idx[5]]; o[6] = t[idx[6]]; o[7] = t[idx[7]];
    }
    for (; x < width; x++) *o++ = t[*idx++];
}

static void row_queued(void *user, int line, int width) { (void)user; host_width = width; host_height = line + 1; }

/* ---- sound hand-off -------------------------------------------------------- */
/* audio/event_queue.c is the ring the game writes. A closed frame is the ring
 * head at that moment. mixer.c is built with audio_event_pop/requeue renamed
 * to host_mix_pop/requeue, so writes it defers to a later frame stay here. */
#define MARKS 64u
static volatile uint32_t s_mark_head, s_mark_tail;
static uint32_t s_mark_count[MARKS];          /* events in each closed frame */
static uint32_t s_closed_total;               /* events ever closed (producer) */
static uint32_t s_left;                       /* events left in the frame being mixed */
#define DEFER_CAP 262144u
static AudioEvent s_defer[DEFER_CAP];
static uint32_t s_defer_n, s_defer_r;
extern uint32_t audio_event_push_total(void);

void genesis_external_audio_frame(void)
{
    uint32_t total = audio_event_push_total();
    s_mark_count[s_mark_head % MARKS] = total - s_closed_total;
    s_closed_total = total;
    __sync_synchronize();
    s_mark_head++;
    if (host_audio_frame_closed) host_audio_frame_closed();
}
unsigned host_audio_pending(void) { return s_mark_head - s_mark_tail; }

int host_mix_pop(AudioEvent *out)
{
    if (s_defer_r < s_defer_n) { *out = s_defer[s_defer_r++]; return 1; }
    if (!s_left) return 0;
    s_left--;
    return audio_event_pop(out);
}
void host_mix_requeue(const AudioEvent *e, size_t n)
{
    if (n > DEFER_CAP) n = DEFER_CAP;
    memcpy(s_defer, e, n * sizeof *e);
    s_defer_n = (uint32_t)n; s_defer_r = 0;
}

static int16_t s_fm[4096 * 2], s_psg[8192];
typedef struct { uint32_t pos; int32_t acc[2]; } Resampler;   /* area average, 16.16 */
static Resampler s_rf, s_rp;

/* Average `n` input frames (rate in) down to HOST_AUDIO_RATE, adding to out. */
static size_t resample(Resampler *r, const int16_t *in, size_t n, unsigned ch, uint32_t rate,
                       int32_t *out, size_t cap)
{
    const uint32_t step = (uint32_t)(((uint64_t)HOST_AUDIO_RATE << 16) / rate);  /* out per in */
    size_t made = 0;
    uint32_t pos = r->pos;
    int32_t al = r->acc[0], ar = r->acc[1];
    for (size_t i = 0; i < n; i++) {
        int32_t l = in[i * ch], rr = in[i * ch + ch - 1];
        uint32_t next = pos + step;
        if (next >= 0x10000u) {
            uint32_t head = 0x10000u - pos;            /* part that finishes this output */
            al += (int32_t)((l * (int32_t)(head >> 2)) >> 6);
            ar += (int32_t)((rr * (int32_t)(head >> 2)) >> 6);
            if (made < cap) { out[made * 2] += al >> 8; out[made * 2 + 1] += ar >> 8; made++; }
            pos = next - 0x10000u;
            al = (l * (int32_t)(pos >> 2)) >> 6; ar = (rr * (int32_t)(pos >> 2)) >> 6;
        } else {
            al += (l * (int32_t)(step >> 2)) >> 6; ar += (rr * (int32_t)(step >> 2)) >> 6;
            pos = next;
        }
    }
    r->pos = pos; r->acc[0] = al; r->acc[1] = ar;
    return made;
}

size_t host_audio_render(int16_t *stereo)
{
    static int32_t mix[HOST_AUDIO_MAX * 2];
    size_t fn = 0, pn = 0;
    if (s_mark_head == s_mark_tail) return 0;
    __sync_synchronize();
    s_left = s_mark_count[s_mark_tail % MARKS];
    s_defer_r = 0;
    if (!s_defer_n) s_defer_r = 0;
    audio_mixer_drain(895780u, s_fm, 4096, &fn, s_psg, 8192, &pn);
    if (s_defer_r >= s_defer_n) s_defer_n = s_defer_r = 0;
    memset(mix, 0, sizeof mix);
    size_t a = resample(&s_rf, s_fm, fn, 2, ym2612_sample_rate(), mix, HOST_AUDIO_MAX);
    size_t b = resample(&s_rp, s_psg, pn, 1, psg_sample_rate(), mix, HOST_AUDIO_MAX);
    size_t n = a < b ? a : b;
    for (size_t i = 0; i < n * 2; i++) {
        int32_t v = mix[i];
        stereo[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    __sync_synchronize();
    s_mark_tail++;
    return n;
}

/* ---- life cycle ------------------------------------------------------------ */
static uint32_t crc32_of(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}

int host_init(const uint8_t *rom, size_t size)
{
    if (size != g_game_spec.expected_rom_size) return HOST_ERR_SIZE;
    if (crc32_of(rom, size) != g_game_spec.expected_rom_crc32) return HOST_ERR_CRC;
    machine_init();
    glue_init(rom, (cc_u32l)size);
    audio_mixer_init();
    gbus_sram_setup(&g_machine.bus, (uint32_t)size);
    if (g_game_spec.on_post_reset) g_game_spec.on_post_reset();
    genesis_stage_begin();
    return 0;
}

void host_frame(uint16_t pad1)
{
    static GenesisIndexedSink sink = { .argb = row_argb, .indexed = row_indexed, .queued = row_queued,
                                       .rgb565_stride = HOST_ROW_STRIDE, .rgb565_rows = HOST_MAX_ROWS };
#if !GVDP_FAST_CHECK
    sink.rgb565 = host_pixels;
#endif
    GenesisSimInput in;
    memset(&in, 0, sizeof in);
    in.pad[0] = pad1;
    in.human_mask = 1;
    GenesisSimHooks hooks;
    memset(&hooks, 0, sizeof hooks);
    hooks.sink = host_pixels ? genesis_indexed_sink_adapter : NULL;
    hooks.sink_user = &sink;
    genesis_sim_step(&in, NULL, &hooks);
    gvdp_lines_sync(&g_machine.vdp);     /* the picture is complete */
}

/* ---- save states -------------------------------------------------------------
 * The engine's whole-machine snapshot holds the suspended game stack, so it is
 * only valid in the build that wrote it: the header names that build. */
typedef struct { char magic[8]; char build[56]; uint32_t len, crc; } StateHeader;

static void sound_to_ring(void)
{
    /* Idle sound side: put the writes it deferred back into the game's ring. */
    if (s_defer_n > s_defer_r) {
        audio_event_requeue(s_defer + s_defer_r, s_defer_n - s_defer_r);
    }
}
static void sound_from_ring(void)
{
    AudioEvent e;
    s_defer_n = s_defer_r = 0;
    while (s_defer_n < DEFER_CAP && audio_event_pop(&e)) s_defer[s_defer_n++] = e;
    s_mark_head = s_mark_tail = 0;
    s_closed_total = audio_event_push_total();
}

size_t host_state_size(void) { return sizeof(StateHeader) + genesis_rb_bound() + (s_defer_n - s_defer_r) * sizeof(AudioEvent); }

size_t host_state_write(void *dst, size_t cap)
{
    StateHeader h;
    memset(&h, 0, sizeof h);
    if (cap < sizeof h) return 0;
    sound_to_ring();
    size_t n = genesis_rb_save((uint8_t *)dst + sizeof h, cap - sizeof h);
    sound_from_ring();
    if (!n) return 0;
    memcpy(h.magic, "GEN3DS1", 8);
    snprintf(h.build, sizeof h.build, "%s", k_game_build);
    h.len = (uint32_t)n;
    h.crc = crc32_of((uint8_t *)dst + sizeof h, n);
    memcpy(dst, &h, sizeof h);
    return n + sizeof h;
}

int host_state_is_ours(const void *head64)
{
    StateHeader h, want;
    memcpy(&h, head64, 64);
    memset(&want, 0, sizeof want);
    snprintf(want.build, sizeof want.build, "%s", k_game_build);
    return !memcmp(h.magic, "GEN3DS1", 8) && !memcmp(h.build, want.build, sizeof h.build);
}

int host_state_read(const void *src, size_t len)
{
    StateHeader h, want;
    if (len < sizeof h) return 0;
    memcpy(&h, src, sizeof h);
    memset(&want, 0, sizeof want);
    snprintf(want.build, sizeof want.build, "%s", k_game_build);
    if (memcmp(h.magic, "GEN3DS1", 8) || memcmp(h.build, want.build, sizeof h.build)) return 0;
    if (h.len != len - sizeof h || crc32_of((const uint8_t *)src + sizeof h, h.len) != h.crc) return 0;
    if (!genesis_rb_load((const uint8_t *)src + sizeof h, h.len)) return 0;
    sound_from_ring();
    return 1;
}

