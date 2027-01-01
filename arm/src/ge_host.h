/* ge_host.h -- between the console's files (arm_*) and the ones that know the game (gfx_arm.c, ge_*). */
#ifndef GE_HOST_H
#define GE_HOST_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* ---- the drawing (gfx_arm.c) */
void gfx_picture(const void *list);                     /* describes it and hands it over */
void gfx_wrote(const void *addr);                       /* the texels there have changed */
void gfx_forget(void);                                  /* all textures: a stage goes */

/* ---- the game (ge_main.cpp) */
int ge_main(void);                                      /* starts it; returns only when it can't */

/* ---- pads (arm_pads.c): player `n`'s; 0 when there is no such pad. N64 buttons and the stick, -80..80 with up positive; what the two-stick
 * controls read (GE_XBOX_*, ge_native_input.h), the pad's two sticks, and whether it has two */
typedef struct GePad { uint16_t buttons; int8_t x, y; uint32_t pad; int8_t lx, ly, rx, ry; uint8_t two; } GePad;
int arm_pad_read(int n, GePad *p);

/* ---- the sound (arm_sound.cpp): 22050 samples a second, left and right */
int arm_sound_start(void);
void arm_sound_put(const int16_t *pcm, unsigned frames);
int arm_sound_left(void);                               /* frames that are still to be played */
int arm_sound_ran_out(void), arm_sound_loudest(void);   /* (for the log) */
#ifdef __cplusplus
}
#endif
#endif
