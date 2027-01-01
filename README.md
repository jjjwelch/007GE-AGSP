# GoldenEye 007 for the AGSP console

A native ARM version of *GoldenEye 007* (N64, 1997) for the AGSP, an RK3036 retro console (two Cortex-A7 cores at 1.2 GHz, Mali-400 graphics, 32-bit ARM Linux). It is the game's own code compiled for the console, with its own drawing and sound. It is not an emulator.

**Status:** finished, tested on the console, and in the AGSP Game Tool. LAN matches have only been tested between two copies on a PC so far.

The console port is on the [`agsp-arm-port`](https://github.com/jjjwelch/007GE-AGSP/tree/agsp-arm-port) branch. The default branch is the project it was made from.

## You need your own ROM

The **US** release, SHA-1 `abe01e4aeb033b6c0836819f549c791b26cfde83`. The ROM is not in this repository.

## What it does

* The missions, and split-screen matches for up to four players
* LAN matches: two to four consoles on one network, one player on each
* 1280x720 in 16:9, with more to see at the sides
* 60 pictures a second where the console manages it, else 30
* Two-stick controls, as well as the N64's own styles
* HD textures, if you want them: made from [GoldenEye 007 HD](https://github.com/GhostlyDark/GoldenEye-007-HD) by intermissionfb, GhostlyDark and dickalan (the pack is not included)

## Getting it onto the console

The [AGSP Game Tool](https://github.com/jjjwelch/AGSPGameTool) (Windows) makes the finished game folder from your ROM. Copy it to `Games/Native/` on the SD card and start it from the Native Launcher.

## Controls

| Game | Standard / PlayStation pad | The console's own joystick |
| --- | --- | --- |
| Move, look | left stick, right stick | stick; Select + stick looks up and down and steps aside |
| Fire | L2 or R2 | Trigger (right bumper) |
| Aim | L1 or R1 | Menu (left bumper) |
| Use, reload | X / Square | B |
| Next weapon | A or Y / Cross or Triangle | A |
| Previous weapon | B / Circle | |
| Crouch | left stick click, held | |
| Watch, pause | Start / Options | Start |

Player 1 is the first pad that is plugged in or paired; the console's own joystick comes after those. Any button can be moved on the
[AGSP Game Tool](https://github.com/jjjwelch/AGSPGameTool)'s Controls tab, which writes a `buttons.txt` next to the game. Hold **Home** (the PS button) for about a second to leave.

## Settings

`ge007.ini` next to the game: `renderheight` (720), `renderwidth`, `widescreen`, `fps`, `hdtextures`, `audiolatency`, `novsync`, `lanfind`. They are explained in the [README that comes with the game](https://github.com/jjjwelch/007GE-AGSP/blob/agsp-arm-port/arm/package/README.txt), and so is how to set up a LAN match.

## How it is put together

The game is in [`src/007xb`](https://github.com/jjjwelch/007GE-AGSP/tree/agsp-arm-port/src/007xb), shared with the Xbox version; what is the console's own there is under `GE_ARM`. The drawing, the sound output, the pads and the pace of the pictures are in [`arm/src`](https://github.com/jjjwelch/007GE-AGSP/tree/agsp-arm-port/arm/src):

* `gfx_arm.c` turns the game's display lists into one compact description of the picture, `gpu_draw_arm.c` draws it with OpenGL ES 2 on a thread of its own
* `tex_hd.c` reads the HD textures while the game runs
* `arm_pace.c` chooses 60 or 30 pictures a second as you play
* `arm_*.c` is what the console ports share: pads, settings, logs and the way back to RetroArch

[`tools/arm/test`](https://github.com/jjjwelch/007GE-AGSP/tree/agsp-arm-port/tools/arm/test) runs the game on a PC under qemu, with made-up pads and pictures saved to files.

## Building

```
GE_SDL=PATH python3 tools/arm/build_arm.py                     # build-arm/ge007.arm
python3 tools/arm/make_recipe.py ROM build-arm/ge007.arm OUT   # what the Game Tool ships: the program without what its tables share with the ROM
python3 tools/arm/hd_ge.py PACK ge007hd.dat                    # the HD textures
```

The compiler is `pip install ziglang`; the static SDL2 all these ports use is built by [`build_sdl.sh`](https://github.com/jjjwelch/Diddy-Kong-Racing-X-AGSP/blob/agsp-arm-port/tools/arm/build_sdl.sh). `tools/arm/ge_conv.py` makes `ge007.dat` from your ROM (the Game Tool does it): it is git-ignored, and not to be shared.

## Where it comes from

[007xb](https://github.com/Darkone83/007xb) by Darkone83, built on the [GoldenEye 007 decompilation](https://github.com/n64decomp/007) and the [PC port](https://github.com/jkdansereau/goldeneye-pc-port). See [LICENSING.md](LICENSING.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The original README, about the Xbox version, is kept as [README.xbox.md](README.xbox.md).
