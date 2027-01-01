/* ge_testgame.c -- the game's side of the test build (see testsdl.c). */
#include <ultra64.h>
#include <stdio.h>
#include <stdlib.h>
#include "ge_host.h"
extern int gTestSwaps;
void T_picture(const void *list)
{
    gfx_picture(list);
}
