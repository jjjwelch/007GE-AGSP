/* arm.h -- what arm/'s files share. */
#ifndef ARM_H
#define ARM_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
int arm_cfg_int(const char *key, int def);              /* ge007.ini (next to the program): key=value lines */
const char *arm_cfg_str(const char *key, const char *def);
void arm_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));       /* ge007.log; the last run's is ge007.prev.log */
void arm_log_flush(void);
uint64_t arm_now_ms(void);
void arm_exit_now(void);
void arm_fpu_setup(void);                               /* every thread that runs the game's code */
void arm_display_beat(double us);                       /* the display showed a picture then */

void arm_pads_init(void);                               /* arm_pads.c */
void gfx_init(void);                                    /* gfx_arm.c */

/* ---- time (arm_sys.c): the game is told of the video's fields, 60 a second */
uint64_t arm_game_us(void);                             /* microseconds; the test build has its own */
void arm_field_wait(void);                              /* until the next field */
void arm_thread_name(const char *name);                 /* for the log */
/* ---- how many pictures a second (arm_pace.c) */
enum { PACE_GAME, PACE_LIST, PACE_DRAW, PACE_PARTS };
int arm_pace_fields(void);                              /* of the display's 60ths, that a picture is to be shown: 1 or 2 */
void arm_pace_picture(void);                            /* the game's thread has handed a picture's list over */
void arm_pace_done(int part);                           /* a thread has done its part of a picture */

void arm_picture_done(void);                            /* once a picture, after it is handed over */
#ifdef __cplusplus
}
#endif
#endif
