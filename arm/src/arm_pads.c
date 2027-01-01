/* arm_pads.c -- the console's pads (SDL) as the N64's four controllers.
 *
 * Players: the pads that are plugged in or paired, in SDL's order, then the console's own (always listed first by the system).
 *
 * Which pad button is which N64 button comes from buttons.txt (arm_padmap.h; the AGSP Game Tool's Controls tab writes it), or from the built-in layout,
 * which is the same text. */
#define _GNU_SOURCE
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arm.h"
#include "ge_host.h"

#define MAXSRC 8
#define STICK_MAX 80            /* the N64 stick's full deflection */
#define DEAD 7000               /* of the pad's stick's 32767, round the centre */

typedef struct {
    SDL_JoystickID id;
    SDL_GameController *gc;
    SDL_Joystick *js;
    int stock;
    int kind;                   /* K_CONSOLE, K_PS4 or K_PAD: the buttons.txt section */
    int idx;                    /* SDL's device index (for the log) */
    uint32_t prev;
} Src;

static Src sSrc[MAXSRC];
static int sSrcN, sSeen = -1;

#include "arm_padmap.h"

static int is_stock(int idx)
{
    const char *n = SDL_JoystickNameForIndex(idx);

    return (n && (strstr(n, "ShanWan") || strstr(n, "Shanwan") || strstr(n, "SHANWAN"))) || SDL_JoystickGetDeviceVendor(idx) == 0x20bc;
}

static void rescan(void)
{
    int i, pass, n = SDL_NumJoysticks();

    if (!sMapsLoaded) load_maps();
    for (i = 0; i < sSrcN; i++)
    {
        if (sSrc[i].gc) SDL_GameControllerClose(sSrc[i].gc);
        else if (sSrc[i].js) SDL_JoystickClose(sSrc[i].js);
    }
    sSrcN = 0;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < n && sSrcN < MAXSRC; i++)
        {
            Src *s = &sSrc[sSrcN];

            if (is_stock(i) != pass) continue;
            memset(s, 0, sizeof(*s));
            s->stock = pass;
            s->idx = i;
            s->kind = pass ? K_CONSOLE : SDL_JoystickGetDeviceVendor(i) == 0x054c ? K_PS4 : K_PAD;
            if (SDL_IsGameController(i)) s->gc = SDL_GameControllerOpen(i);
            /* The built-in layout reads a PlayStation pad by SDL's names, as every other; only a buttons.txt speaks its raw button numbers. */
            if (s->kind == K_PS4 && s->gc && !sHaveButtonsFile) s->kind = K_PAD;
            s->js = s->gc ? SDL_GameControllerGetJoystick(s->gc) : SDL_JoystickOpen(i);
            if (!s->js) continue;
            s->id = SDL_JoystickInstanceID(s->js);
            sSrcN++;
        }
    if (sSeen != n)
    {
        for (i = 0; i < n; i++)
            arm_log("pad: #%d \"%s\" %04x:%04x is a gamecontroller: %d (%s)\n", i, SDL_JoystickNameForIndex(i) ? SDL_JoystickNameForIndex(i) : "?",
                    SDL_JoystickGetDeviceVendor(i), SDL_JoystickGetDeviceProduct(i), SDL_IsGameController(i) ? 1 : 0,
                    is_stock(i) ? "[console]" : SDL_JoystickGetDeviceVendor(i) == 0x054c ? "[ps4]" : "[pad]");
        for (i = 0; i < sSrcN; i++) arm_log("pad: player %d is #%d\n", i + 1, sSrc[i].idx);
        sSeen = n;
    }
}

/* a joystick's state is only current after its event pump: once a millisecond at most, the game asks several times a picture */
static void poll(void)
{
    static uint64_t lastCheck, lastPump;
    const uint64_t now = arm_now_ms();

    if (now != lastPump)
    {
        lastPump = now;
        SDL_PumpEvents();
        SDL_JoystickUpdate();
        SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);         /* the state is read directly; nothing else takes them */
    }
    if (sSeen < 0 || (now - lastCheck > 1000 && SDL_NumJoysticks() != sSeen)) { lastCheck = now; rescan(); }
}

void arm_pads_init(void) { poll(); }

/* -32768..32767 with a dead zone, to the N64's -80..80 */
static int axis(int v)
{
    int m = v < 0 ? -v : v;

    if (m <= DEAD) return 0;
    m = (m - DEAD) * STICK_MAX / (32767 - DEAD);
    if (m > STICK_MAX) m = STICK_MAX;
    return v < 0 ? -m : m;
}

/* the same button is not given something to do by the map already */
static int is_free(const Map *m, const char *t)
{
    int a, i, k;

    for (a = 0; a < NACT; a++)
    {
        if (!(sActs[a].mask & (PM_A | PM_B | PM_Z | PM_L | PM_R | PM_START))) continue;
        for (i = 0; i < m->act[a].n; i++) for (k = 0; k < m->act[a].c[i].n; k++) if (!strcmp(m->act[a].c[i].tok[k], t)) return 0;
    }
    return 1;
}

/* The two-stick controls read a pad by the names of an Xbox pad's buttons (ge_native_input.h's bits): X use and reload, Y and B the next and the last
 * weapon, LT aim, RT fire, the left stick's click crouch, up and down the sight's zoom. What the map (buttons.txt) makes B, A, L or R and Z does these
 * first; the pad's Y, B and stick click add what is left, unless the map uses them. */
static uint32_t two_stick_buttons(const Src *s, unsigned act)
{
    const Map *m = &sMap[s->kind];
    uint32_t r = 0;

    if (act & PM_B) r |= 1 << 2;
    if (act & PM_A) r |= 1 << 3;
    if (act & (PM_L | PM_R)) r |= 1 << 6;
    if (act & PM_Z) r |= 1 << 7;
    if (act & PM_START) r |= 1 << 8;
    if (act & PM_DU) r |= 1 << 12;
    if (act & PM_DD) r |= 1 << 13;
    if (!s->gc) return r;
    if (tok_down(s, "y") && is_free(m, "y")) r |= 1 << 3;
    if (tok_down(s, "b") && is_free(m, "b")) r |= 1 << 1;
    if (tok_down(s, "ls") && is_free(m, "ls")) r |= 1 << 10;
    return r;
}

static int two_sticks(const Src *s)
{
    if (s->stock) return 0;
    return s->gc ? SDL_GameControllerHasAxis(s->gc, SDL_CONTROLLER_AXIS_RIGHTX) : SDL_JoystickNumAxes(s->js) >= 4;
}

/* player n's pad, 0..3: what it holds as N64 buttons and the stick, and as itself */
int arm_pad_read(int n, GePad *p)
{
    static const struct { unsigned act, bit; } to[] = {
        { PM_A, 0x8000 }, { PM_B, 0x4000 }, { PM_Z, 0x2000 }, { PM_START, 0x1000 }, { PM_DU, 0x0800 }, { PM_DD, 0x0400 }, { PM_DL, 0x0200 }, { PM_DR, 0x0100 },
        { PM_L, 0x0020 }, { PM_R, 0x0010 }, { PM_CU, 0x0008 }, { PM_CD, 0x0004 }, { PM_CL, 0x0002 }, { PM_CR, 0x0001 },
    };
    unsigned act = 0;
    int a, x, y;
    size_t i;
    Src *s;

    memset(p, 0, sizeof(*p));
    if (n == 0) poll();
    if (n >= sSrcN) return 0;
    s = &sSrc[n];
    log_presses(s);
    for (a = 0; a < NACT; a++) if (list_down(s, &sMap[s->kind].act[a])) act |= sActs[a].mask;
    if (s->gc && SDL_GameControllerGetButton(s->gc, SDL_CONTROLLER_BUTTON_GUIDE)) { extern volatile uint64_t arm_pad_guide_ms; arm_pad_guide_ms = arm_now_ms(); }
    for (i = 0; i < sizeof(to) / sizeof(to[0]); i++) if (act & to[i].act) p->buttons |= (uint16_t)to[i].bit;
    src_stick(s, sMap[s->kind].stick, &x, &y);
    p->x = (int8_t)axis(x);
    p->y = (int8_t)-axis(y);
    if (s->stock && (act & (PM_CU | PM_CD | PM_CL | PM_CR))) p->x = p->y = 0;      /* its one stick looks and steps aside then, and doesn't walk */
    p->pad = two_stick_buttons(s, act);
    p->two = (uint8_t)two_sticks(s);
    stick_xy(s, 0, &x, &y);
    p->lx = (int8_t)axis(x); p->ly = (int8_t)-axis(y);
    stick_xy(s, 1, &x, &y);
    p->rx = (int8_t)axis(x); p->ry = (int8_t)-axis(y);
    return 1;
}
