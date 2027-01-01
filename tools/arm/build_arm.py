#!/usr/bin/env python3
"""GoldenEye 007 for the AGSP console (32-bit ARM Linux, Mali GLES2, SDL2 KMSDRM): the game's own code from the Xbox project's file list
(src/007xb/007xb.vcxproj), compiled with zig for arm-linux-gnueabihf (glibc 2.29); the drawing, the sound, the pads, the picture's pace and the rest of
the console's own are in arm/.

    python3 tools/arm/build_arm.py [-k] [-j N] [--file REGEX] [--no-link] [--sdl DIR]
"""
import argparse, glob, hashlib, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(ROOT, "src", "007xb")
ENG = os.path.join(SRC, "engine")
ARM = os.path.join(ROOT, "arm")
OUT = os.path.join(ROOT, "build-arm")
SDL = os.environ.get("GE_SDL", "/root/arm/sdl")
ZIG = [sys.executable, "-m", "ziglang"]
TARGET = ["-target", "arm-linux-gnueabihf.2.29", "-mcpu=cortex_a7", "-mfloat-abi=hard", "-mfpu=neon-vfpv4"]

# the Xbox's own side: what arm/ has instead
NOT = r"(^|\\)(main|gfx_cc|xb_ge_audio|xb_ge_fast3d|xb_logo|xb_render|xb_video|ge_native_video|ge_nv2a_combiner|gfx_pc|ge_phase0_profile)\.cpp$"
DEFS = ["PORT=1", "GE_XBOX_NATIVE32=1", "_LANGUAGE_C=1", "AVOID_UB=1", "PAL=0", "VERSION_US", "LANG_US", "REFRESH_NTSC", "LEFTOVERDEBUG", "LEFTOVERSPECTRUM",
        "BUGFIX_R0", "BYTEMATCH"]
COMMON = ["-O2", "-g1", "-fno-math-errno", "-fno-stack-protector", "-fms-extensions", "-ffunction-sections", "-fdata-sections", "-fno-sanitize=undefined",
          "-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-DGE_ARM=1", "-DGE_XBOX_PHASE0_PROFILE=0", "-D_FILE_OFFSET_BITS=64"]
LOOSE = ["-w", "-Wno-int-conversion", "-Wno-incompatible-pointer-types", "-Wno-incompatible-function-pointer-types", "-Wno-implicit-int", "-Wno-return-type",
         "-Werror=implicit-function-declaration", "-Wno-return-mismatch"]
ENGINE_INC = ["engine/port/shim", "engine/port/include", "engine/include", "engine/include/PR", "engine/src", "engine/src/game", "engine/src/libultra",
              "engine/src/libultra/audio", "engine", ".", "engine/port/fast3d"]

def sources():
    """(path, group) of everything"""
    text = open(os.path.join(SRC, "007xb.vcxproj"), encoding="utf-8-sig").read()
    for f in re.findall(r'<ClCompile Include="([^"]+)"', text):
        if re.search(NOT, f): continue
        p = os.path.join(SRC, f.replace("\\", os.sep))
        yield p, "engine" if f.startswith("engine") or f.endswith(".c") else "host"
    for p in sorted(glob.glob(os.path.join(ARM, "src", "*.c")) + glob.glob(os.path.join(ARM, "src", "*.cpp")) + glob.glob(os.path.join(ARM, "src", "*.S"))):
        # a file that looks into the game's own structures is compiled as the game is
        yield p, "engine" if re.match(r"(gfx|ge)_", os.path.basename(p)) and p.endswith(".c") else "arm"

def command(src, group, obj):
    cxx = src.endswith(".cpp")
    cmd = ZIG + ["c++" if cxx else "cc"] + TARGET + COMMON + (["-std=gnu++17", "-fno-exceptions", "-fno-rtti", "-D_GNU_SOURCE"] if cxx else ["-std=gnu11"])
    inc = [os.path.join(ARM, "include"), os.path.join(ARM, "src")]
    if group == "engine":
        cmd += LOOSE + ["-funsigned-char", "-fno-builtin-printf", "-fno-builtin-sprintf", "-fno-builtin-sinf", "-fno-builtin-cosf", "-fcommon", "-include", os.path.join(ENG, "port", "include", "ge_xbox_compat.h"), "-include", os.path.join(ARM, "include", "arm_engine.h")]
        cmd += ["-D" + d for d in DEFS]
        if src.endswith("ge_xbox_math.c"): cmd += ["-fno-builtin"]       # fmodf from fmod: the compiler would make it a call of itself
        inc = [os.path.join(SRC, i) for i in ENGINE_INC] + inc
    else:
        cmd += ["-w", "-DGE_XBOX_NATIVE32=1", "-fsigned-char", "-D_GNU_SOURCE"]
        inc += [SRC, SDL, os.path.join(SDL, "include")]
    if os.path.dirname(src) == os.path.join(ARM, "src"): cmd += ["-O3"]
    for i in inc: cmd += ["-I", i]
    return cmd + ["-c", src, "-o", obj, "-MD", "-MF", obj + ".d"]

def obj_of(src): return os.path.join(OUT, "obj", os.path.relpath(src, ROOT) + ".o")

def stale(obj, cmd):
    if not os.path.isfile(obj) or not os.path.isfile(obj + ".cmd") or open(obj + ".cmd").read() != "\n".join(cmd): return True
    t = os.path.getmtime(obj)
    try: deps = re.sub(r"\\\n", " ", open(obj + ".d").read()).split(":", 1)[1].split()
    except (OSError, IndexError): return True
    for d in deps:
        try:
            if os.path.getmtime(d) > t: return True
        except OSError: return True
    return False

def build_one(src, group):
    obj = obj_of(src); cmd = command(src, group, obj)
    if not stale(obj, cmd): return obj, 0, ""
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode == 0: open(obj + ".cmd", "w").write("\n".join(cmd))
    elif os.path.isfile(obj): os.remove(obj)
    return obj, r.returncode, r.stderr

def symbols():
    """ge_rom_symbols.asm (where things are in the cartridge: numbers only) as absolute symbols"""
    src = os.path.join(SRC, "ge_rom_symbols.asm"); s = os.path.join(OUT, "rom_symbols.s"); o = os.path.join(OUT, "obj", "rom_symbols.o")
    if os.path.isfile(o) and os.path.getmtime(o) > os.path.getmtime(src): return o
    os.makedirs(os.path.dirname(o), exist_ok=True)
    with open(s, "w") as f:
        for name, at in re.findall(r"^_(\w+) EQU 0*([0-9A-Fa-f]+)h", open(src).read(), re.M): f.write(".globl %s\n%s = 0x%s\n" % (name, name, at))
    subprocess.check_call(ZIG + ["cc"] + TARGET + ["-c", s, "-o", o])
    return o

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-k", action="store_true"); ap.add_argument("-j", type=int, default=2); ap.add_argument("--file"); ap.add_argument("--no-link", action="store_true"); ap.add_argument("--sdl")
    a = ap.parse_args()
    global SDL
    if a.sdl: SDL = a.sdl
    todo = [(s, g) for s, g in sources() if not a.file or re.search(a.file, s)]
    objs, failed = [], 0
    with ThreadPoolExecutor(a.j) as ex:
        for (s, g), (o, rc, msg) in zip(todo, ex.map(lambda x: build_one(*x), todo)):
            objs.append(o)
            if rc:
                failed += 1
                errs = [l for l in msg.splitlines() if "error:" in l]
                print("FAILED %s: %d errors\n  %s" % (os.path.relpath(s, ROOT), len(errs), "\n  ".join((errs or msg.splitlines())[:6])))
                if not a.k and failed > 5: break
    if failed: print("build: %d files failed" % failed); sys.exit(1)
    if not (a.no_link or a.file):
        subprocess.check_call([sys.executable, os.path.join(HERE, "link_arm.py"), os.path.join(OUT, "ge007.arm"), SDL] + objs + [symbols()])

if __name__ == "__main__":
    main()
