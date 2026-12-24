/* services.c - the engine's desktop services, reduced to what a console needs. */
#include "host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "genesis_runtime.h"
#include "crash_report.h"
#include "runtime_evidence.h"
#include "diagnostic_replay.h"
#include "audio/fm_shadow.h"

/* Every input is live here: no recording, no playback. */
int genesis_replay_begin(GenesisSimInput *in) { (void)in; return 1; }
void genesis_replay_end(void) {}
int genesis_replay_recording(void) { return 0; }
uint64_t genesis_replay_snapshot_saved(void) { return 0; }
void genesis_replay_snapshot_loaded(uint64_t token) { (void)token; }

/* The optional second FM render of the desktop build is not included. */
void fm_shadow_init(void) {}
int fm_shadow_active(void) { return 0; }
int fm_shadow_enabled(void) { return 0; }
void fm_shadow_write(uint8_t p, uint8_t v) { (void)p; (void)v; }
void fm_shadow_advance(uint32_t c) { (void)c; }
void fm_shadow_verify_and_substitute(int16_t *o, size_t n) { (void)o; (void)n; }
void fm_shadow_reset(void) {}

const char *exe_relative(const char *n) { return n; }

/* Addresses the recompiler did not cover run in the fallback interpreter. Log
 * each one once, so a player's log shows what to fix. */
#define SEEN 256
static uint32_t s_seen[RT_EVIDENCE_KIND_COUNT][SEEN];
static int s_seen_n[RT_EVIDENCE_KIND_COUNT];
static const char *const k_kind[RT_EVIDENCE_KIND_COUNT] =
    { "miss", "interpreted", "inner label", "skipped" };
void runtime_evidence_init(const char *a, const char *b, const uint8_t *r, size_t n)
{ (void)a; (void)b; (void)r; (void)n; }
int runtime_evidence_has(RuntimeEvidenceKind k, uint32_t addr)
{
    for (int i = 0; i < s_seen_n[k]; i++) if (s_seen[k][i] == addr) return 1;
    return 0;
}
int runtime_evidence_add(RuntimeEvidenceKind k, uint32_t addr, uint64_t frame, const char *note)
{
    if (runtime_evidence_has(k, addr) || s_seen_n[k] >= SEEN) return 0;
    s_seen[k][s_seen_n[k]++] = addr;
    host_log("[code] %s $%06X frame %u %s", k_kind[k], (unsigned)addr, (unsigned)frame, note ? note : "");
    return 1;
}
void runtime_evidence_sync(RuntimeEvidenceKind k) { (void)k; }
int runtime_evidence_count(RuntimeEvidenceKind k) { return s_seen_n[k]; }
void runtime_evidence_tick(void) {}
void runtime_evidence_flush(void) {}

void crash_report_record_block(uint32_t a) { (void)a; }
const char *crash_report_lookup(uint32_t a) { (void)a; return ""; }
void crash_report_dump_persistent(const char *reason, const struct M68KState *c,
                                  uint32_t addr, int w, uint64_t frame)
{
    char m[240];
    host_log("[crash] %s frame=%u last=%06X w=%d", reason, (unsigned)frame, (unsigned)addr, w);
    host_log("[crash] D %08X %08X %08X %08X %08X %08X %08X %08X", (unsigned)c->D[0], (unsigned)c->D[1],
             (unsigned)c->D[2], (unsigned)c->D[3], (unsigned)c->D[4], (unsigned)c->D[5], (unsigned)c->D[6], (unsigned)c->D[7]);
    host_log("[crash] A %08X %08X %08X %08X %08X %08X %08X %08X SR=%04X PC=%06X", (unsigned)c->A[0], (unsigned)c->A[1],
             (unsigned)c->A[2], (unsigned)c->A[3], (unsigned)c->A[4], (unsigned)c->A[5], (unsigned)c->A[6], (unsigned)c->A[7],
             c->SR, (unsigned)c->PC);
    snprintf(m, sizeof m, "%s (frame %u)", reason, (unsigned)frame);
    host_fatal(m);
}
