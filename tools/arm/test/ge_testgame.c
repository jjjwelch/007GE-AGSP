/* ge_testgame.c -- the game's side of the test build (see testsdl.c):
 *   SB_TOUR=33,34,...    those levels one after the other (LEVELID_*, src/007xb/engine/src/bondconstants.h), for SB_STAY pictures each (default: the last
 *                        for ever), a picture at the end of each;  SB_DIFF=0..3;  SB_PLAYERS=n: as a match of n players
 *   SB_PICK="x y"        what is drawn there (0..1) goes into ge007.log when that picture is taken */
#include <ultra64.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bondconstants.h"
#include "ge_host.h"
extern int gTestSwaps, gTestShoot;
extern char gTestName[64];
extern void bossSetLoadedStage(int stage);
extern void set_selected_difficulty(int), lvlSetSelectedDifficulty(int), set_solo_and_ptr_briefing(int), fileSetCurrentFolder(u32), fileValidateSaves(void);
extern s32 g_StageNum, g_MainStageNum;
extern void arm_exit_now(void);
#undef getenv
char *getenv(const char *);
static int env(const char *n, int def) { const char *p = getenv(n); return p ? atoi(p) : def; }
static const char *none(const void *p) { (void)p; return "?"; }

void T_picture(const void *list)
{
    static int pictures, at, n, stage;
    extern int gGfxPick;
    extern void gfx_pick(float x, float y, const char *(*named)(const void *));
    const char *tour = getenv("SB_TOUR"), *q;
    const int stay = env("SB_STAY", 1 << 30);
    float x, y;

    pictures++;
    if (tour && pictures >= 5 && (n == 0 || pictures - at >= stay))
    {
        int i;

        for (q = tour, i = 0; q && i < n; i++) q = strchr(q, ',') ? strchr(q, ',') + 1 : NULL;
        if (q == NULL) { printf("TEST: all seen\n"); arm_exit_now(); }
        stage = atoi(q);
        if (n == 0) { fileValidateSaves(); fileSetCurrentFolder(0); }
        set_selected_difficulty(env("SB_DIFF", 0));
        lvlSetSelectedDifficulty(env("SB_DIFF", 0));
        if (getenv("SB_PLAYERS"))
        {
            extern s32 selected_num_players, game_length, gamemode, player_char[4], player_handicap[4];
            extern void reset_mp_options_for_scenario(int), setMPWeaponSet(s32);
            

            gamemode = GAMEMODE_MULTI;
            selected_num_players = env("SB_PLAYERS", 2);
            reset_mp_options_for_scenario(env("SB_SCENARIO", 0));
            setMPWeaponSet(env("SB_WEAPONS", 4));
            set_selected_difficulty(DIFFICULTY_MULTI);
            lvlSetSelectedDifficulty(DIFFICULTY_MULTI);
            for (i = 0; i < 4; i++) { player_char[i] = i; player_handicap[i] = 5; }
        }
        else set_solo_and_ptr_briefing(stage);
        printf("TEST: level %d at %d\n", stage, gTestSwaps);
        bossSetLoadedStage(stage);
        at = pictures;
        n++;
    }
    if (tour && (pictures - at == stay / 5 || pictures - at == stay / 2)) { snprintf(gTestName, sizeof(gTestName), "_l%02d", stage); gTestShoot = gTestSwaps + 2; }
    if (tour && pictures - at == stay - 6) { snprintf(gTestName, sizeof(gTestName), "_l%02d", stage); gTestShoot = gTestSwaps + 2; }
    if (getenv("SB_PICK") && sscanf(getenv("SB_PICK"), "%f %f", &x, &y) == 2)
    {
        gGfxPick = 1;
        if (tour && pictures - at == stay - 4) gfx_pick(x, y, none);
    }
    gfx_picture(list);
}
