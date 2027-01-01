/* arm_pace.c -- how many pictures a second.
 *
 * The game goes by the clock: a step is as long as the picture before it was shown, so its speed is right whatever this says. But a picture that is now one
 * and now two of the display's 60ths long is no smooth motion. So it is 60 where that fits, and a steady 30 where it doesn't.
 *
 * Three threads work on a picture one after the other, each on the next one while the others are still at theirs: the game's step, its display list made into
 * triangles, the drawing; and the graphics chip after them. None of them may take longer than a picture is shown, and the first three have two cores between
 * them. Down when pictures come late, whatever the reason; up again only where all of it was measured to fit. How long the chip may take for 60 is learnt:
 * when it didn't fit after all, what it is found to take there is too much, and that is believed less and less as time goes by. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <time.h>
#include "arm.h"
#include "gpu_arm.h"

static double sMs[PACE_PARTS];          /* of the processor's time, for a picture */
static int sFields = 1;                 /* of the display's, that a picture is shown */
static int sFixed = -1;

/* the time this thread has had of a processor, ms */
static double mine(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

/* a thread has done its part of a picture (called by that thread) */
void arm_pace_done(int part)
{
    static __thread double was;
    const double now = mine();

    if (was > 0 && now - was < 200.0) sMs[part] += (now - was - sMs[part]) * 0.1;
    was = now;
}

int arm_pace_fields(void) { return sFields; }

/* the game's thread, once a picture, when it has handed its display list over */
void arm_pace_picture(void)
{
    static uint64_t from;
    static int n, late, fits, hold, learn, pictures, downs, fast;
    static double limit = 14.6;
    const uint64_t now = arm_now_ms();
    double gpu, cpu;

    arm_pace_done(PACE_GAME);
    if (sFixed < 0)
    {
        const int fps = arm_cfg_int("testclock", 0) ? 60 : arm_cfg_int("fps", 0);       /* ge007.ini: 60, 30 or 20; 0: as it goes */

        sFixed = fps > 0 ? fps >= 60 ? 1 : fps >= 30 ? 2 : 3 : 0;
        if (sFixed) sFields = sFixed;
    }
    if (from == 0 || now - from > 1500) { from = now; n = 0; return; }          /* (something was loaded) */
    n++;
    pictures++;
    if (sFields == 2 && !sFixed && pictures % 8 == 0) gpu_ask_ms();
    if (n < 15) return;
    gpu = gpu_last_ms();
    cpu = sMs[PACE_GAME] + sMs[PACE_LIST] + sMs[PACE_DRAW];
    {
        const double took = (double)(now - from) / n * (60.0 / 1000.0);         /* in the display's 60ths, a picture */

        from = now;
        n = 0;
        fast += sFields == 1;
        if (hold > 0) hold--;
        if (learn > 0 && --learn == 0 && gpu > 0.0) limit = fmax(11.0, fmin(limit, gpu * 0.95));
        limit = fmin(14.6, limit + 0.02);
        if (!sFixed && sFields == 1)
        {
            late = took > 1.12 ? late + 1 : 0;
            if (late >= 2) { sFields = 2; late = fits = 0; hold = 6; learn = 4; downs++; gpu_forget_ms(); }
        }
        else if (!sFixed)
        {
            const int room = took < 2.1 && sMs[PACE_GAME] < 12.5 && sMs[PACE_LIST] < 12.5 && sMs[PACE_DRAW] < 12.5 && cpu < 27.0 && gpu > 0.0 && gpu < limit;

            fits = room && hold == 0 ? fits + 1 : 0;
            if (fits >= 3) { sFields = 1; fits = late = 0; }
        }
    }
    {
        static unsigned windows;

        if (++windows % 24 == 0)
        {
            arm_log("pace: %d pictures a second now (60 for %d%% of the time, %d times down); a picture: the game %.1f ms, its list %.1f, drawing it %.1f; the graphics chip %.1f (60 below %.1f)\n",
                    60 / sFields, fast * 100 / 24, downs, sMs[PACE_GAME], sMs[PACE_LIST], sMs[PACE_DRAW], gpu, limit);
            fast = downs = 0;
        }
    }
}
