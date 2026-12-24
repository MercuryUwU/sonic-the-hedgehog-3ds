/* spec.c - Sonic the Hedgehog (Genesis, 1991, JUE REV00) for the 3DS port.
 * Trimmed from SonicTheHedgehogRecomp game/sonic1_spec.c and sonic1_audio.c:
 * the original game only, without the desktop port's widescreen and mods. */
#include "game_spec.h"
#include "genesis_runtime.h"
#include "host.h"
#include <string.h>

const char *const k_game_id = "Sonic1";
const char *const k_game_title = "Sonic The Hedgehog";
const unsigned k_panel_rgb = 0x123C8C;
const char *const k_game_need = "Sonic The Hedgehog (first release, REV00)";
const char *const k_game_build = "sonic1-" PORT_VERSION " " __DATE__ " " __TIME__;

static void entry(void)  { recomp_call_addr(0x000206u); }
static void vblank(void) { recomp_call_addr(0x000B10u); }
static void hblank(void) { recomp_call_addr(0x001126u); }

/* The sound driver's "is a song playing" byte: the driver skips PlaySoundID. */
static void post_reset(void) { g_ram[0xF009] = 0x80; }

static int hook(uint32_t pc)
{
    /* cfFadeInToPrevious after the extra-life jingle: the jingle used the DAC,
     * the restored song may use FM6, so give the channel back to FM. */
    if (pc == 0x72B24u && (g_ram[0xF160] & 128) && !(g_ram[0xF040] & 128)) {
        M68KState saved = g_cpu;
        g_cpu.D[0] = 0x2B; g_cpu.D[1] = 0;
        recomp_call_addr(0x7272Eu);
        g_cpu = saved;
    }
    return 0;
}

const GameSpec g_game_spec = {
    .logical_players     = 1,
    .display_name        = "Sonic the Hedgehog",
    .short_name          = "Sonic1",
    .expected_rom_crc32  = 0xF9394E97u,
    .expected_rom_size   = 0x80000u,
    .call_entry_point    = entry,
    .call_vblank         = vblank,
    .call_hblank         = hblank,
    .dispatch_main_loop_pc = 0x000388u,
    .on_post_reset       = post_reset,
    .instruction_hook    = hook,
};
