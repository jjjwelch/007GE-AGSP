// ge_main.cpp -- what the game asks of its machine, on the console: its start, the display lists it hands over, the sound, the pads. The threads, message
// queues, the cartridge, the saves and the network are the port's own (src/007xb/xb_ge_*.cpp, ge_native_platform.cpp, ge_lan*.cpp).
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "arm.h"
#include "gpu_arm.h"
#include "ge_host.h"
#include "ge_lan.h"
#include "ge_lan_game.h"
#include "ge_native_audio.h"
#include "ge_native_platform.h"
#include "ge_native_video.h"
#include "ge_original_input.h"
#include "xb_archive.h"
#include "xb_ge_libultra.h"
#include "xb_ge_runtime.h"

extern "C" void mainproc(void* arg);

static GERuntime sRuntime;

// ---- the picture: a display list is described for the graphics chip by the thread that runs the game's graphics tasks
static bool Graphics(void* task, void*) { return geNativeTaskGraphics(task) != 0; }
static bool Sound(void* task, void*) { return geNativeTaskAudio(task) != 0; }
static bool Commands(void* commands, GEOSU64, void*) { return geNativeRunGraphics(geNativeAddressToPointer((uintptr_t)commands), 8) != 0; }

extern "C" int geNativeRunGraphics(void* commands, unsigned) {
    static bool named;
    if (!named) {
        named = true;
        prctl(PR_SET_NAME, "lists", 0, 0, 0);
        arm_fpu_setup();
    }
    gfx_picture(commands);
    arm_pace_done(PACE_LIST);
    arm_picture_done();
    return 1;
}
extern "C" float videoGetDisplayAspectRatio(void) {
    int w, h;
    if (GE_LanGameActive()) return 16.0f / 9.0f;        // what is in sight is part of the match: the same for every console in it
    if (!arm_cfg_int("widescreen", 1)) return 4.0f / 3.0f;
    gpu_screen(&w, &h);
    return h > 0 ? (float)w / (float)h : 4.0f / 3.0f;
}
extern "C" void videoResetTextureCache(void) { gpu_frames_done(); gfx_forget(); }
extern "C" void videoUpdateNativeResolution(int, int) {}
extern "C" int gfx_texture_cache_count(void) { return 0; }
extern "C" void GENativeVideo_BootStep(const char* step) { static int n; if (n++ < 4) arm_log("start: %s\n", step); }
extern "C" void GENativeVideo_BootFrameReady(const void*) {}
extern "C" void GENativeVideo_TraceStage(int stage) { arm_log("stage %d\n", stage); }

// ---- the sound: made by the game's own synthesizer as its sound thread describes it
// What is put by: the game makes as much as it is told was played, and a little that is always there bridges a moment when its thread comes late.
static int sSpare = 1600;
extern "C" int GEAudio_IsReady(void) { return 1; }
extern "C" void audioSetNextBuffer(const int16_t* pcm, uint32_t bytes) { arm_sound_put(pcm, bytes / 4); }
extern "C" uint32_t audioGetAiLengthBytes(void) {
    const int left = arm_sound_left() - sSpare;
    return left > 0 ? (uint32_t)left * 4 : 0;
}
extern "C" unsigned long long audioDumpBytePos(void) { return 0; }
int GEAudio_Init() { return arm_sound_start() == 0; }
void GEAudio_Shutdown() {}

// ---- the pads
static void Pads(void) {
    for (int i = 0; i < 4; i++) {
        GePad p;
        if (!arm_pad_read(i, &p)) {
            GEGameInput_UpdateXbox((unsigned)i, 0, 0, 0, 0, nullptr);
            continue;
        }
        GEGameXboxState x;
        memset(&x, 0, sizeof(x));
        x.buttons = p.pad;
        x.move_x = p.lx; x.move_y = p.ly;
        x.look_x = p.rx; x.look_y = p.ry;
        x.connected = 1;
        GEGameInput_UpdateXbox((unsigned)i, 1, p.buttons, p.x, p.y, p.two ? &x : nullptr);
    }
}

extern "C" void geNativeSavesFlush(void);
extern "C" void ge_flush_saves(void) { geNativeSavesFlush(); }

static void Fatal(void) { arm_log("the game stopped: %s\n", GENativePlatform_Error()); }

extern "C" int ge_main(void) {
    static XBArchive archive;
    const char* data = "ge007.dat";

    sSpare = arm_cfg_int("audiospare", 1600);
    GEGameInput_Reset();
    /* lanport, lanfind=a.b.c.d:port -- for a network that lets no broadcast through: where the other consoles are looked for */
    GE_LanInit((unsigned)arm_cfg_int("lanport", 0));
    {
        const char* find = arm_cfg_str("lanfind", "");
        const char* colon = strchr(find, ':');
        char ip[24];
        snprintf(ip, sizeof(ip), "%.*s", (int)(colon ? colon - find : (long)strlen(find)), find);
        if (ip[0]) GE_LanSetDiscoveryAddress(ip, colon ? (unsigned)atoi(colon + 1) : GE_LAN_PORT);
    }
    if (!archive.Open(data)) { arm_log("%s: %s\n", data, archive.Error()); return -1; }
    GE_LanSetContentFingerprint(archive.ContentFingerprint());
    if (!sRuntime.Init(archive, data)) { arm_log("start: %s\n", sRuntime.Error()); return -1; }
    if (!GENativePlatform_Bind(&sRuntime, ".") || romdataInit() != 0) { arm_log("start: %s\n", GENativePlatform_Error()); return -1; }
    GEAudio_Init();
    GENativePlatform_SetFatalHook(Fatal);
    GEOSInstallRSPRunner(Graphics, nullptr);
    GEOSInstallAudioRunner(Sound, nullptr);
    GEOSInstallDPRunner(Commands, nullptr);
    Pads();
    GEGameInput_PublishLanPhysical();
    if (!sRuntime.RunOriginalMain(mainproc)) { arm_log("start: %s\n", sRuntime.Error()); return -1; }
    prctl(PR_SET_NAME, "pads", 0, 0, 0);
    for (;;) {
        Pads();
        GEGameInput_PublishLanPhysical();
        GE_LanService();
        if (GENativePlatform_HasFatalError()) { usleep(300000); arm_log_flush(); sleep(3); return -1; }
        usleep(GE_LanIsMatch() ? 4000 : 8000);      // (a match sends and waits for its packets here)
    }
}
