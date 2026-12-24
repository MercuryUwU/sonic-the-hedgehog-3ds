/* host.h - shared between the PC test host and the 3DS app. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HOST_ROW_STRIDE 512
#define HOST_MAX_ROWS   480
#define HOST_AUDIO_RATE 32728
#define HOST_AUDIO_MAX  640          /* stereo frames one game frame can yield */

extern uint16_t *host_pixels;        /* RGB565, HOST_ROW_STRIDE wide; NULL skips drawing */
extern int host_width, host_height;  /* size of the last drawn frame */
extern const char *const k_game_id;      /* folder and file name, e.g. "Sonic1" */
extern const char *const k_game_title;
extern const char *const k_game_build;
extern const char *const k_game_need;    /* which ROM, in words */
extern const unsigned k_panel_rgb;       /* bottom screen colour */

int    host_init(const uint8_t *rom, size_t size);     /* 0 = ok, else HOST_ERR_* */
enum { HOST_ERR_SIZE = 1, HOST_ERR_CRC = 2 };
void   host_frame(uint16_t pad1);                      /* one game frame, GPAD_* bits */

/* Audio: the game thread closes a frame, the sound side renders it. The two
 * may run on different cores; one producer, one consumer. */
unsigned host_audio_pending(void);                     /* closed, not yet rendered */
size_t   host_audio_render(int16_t *stereo);           /* renders one frame, returns frames */
extern void (*host_audio_frame_closed)(void);          /* wakes the sound thread */

/* Save states. The sound side must be idle (host_audio_pending() == 0 and no
 * render running) for both. */
size_t host_state_size(void);
size_t host_state_write(void *dst, size_t cap);
int    host_state_read(const void *src, size_t len);   /* 1 = ok, 0 = refused */

int    host_state_is_ours(const void *head64);        /* first 64 bytes: written by this build? */

void host_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void host_fatal(const char *msg) __attribute__((noreturn));
#ifdef __cplusplus
}
#endif
