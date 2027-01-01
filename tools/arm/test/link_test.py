#!/usr/bin/env python3
"""link_test.py OUT -- the console program with an off-screen Mesa context instead of SDL's video half (testsdl.c, ge_testgame.c), from the objects
build_arm.py made, for qemu-arm. The EGL headers come from KHR (an SDL source's src/video/khronos)."""
import os, re, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(HERE))
import build_arm as A
out = os.path.abspath(sys.argv[1]); W = os.path.join(A.OUT, "test"); os.makedirs(W, exist_ok=True)
SDL = A.SDL
def cc(path, group, inc=[]):
    o = os.path.join(W, os.path.basename(path) + ".o"); src = os.path.join(HERE, path)
    if os.path.isfile(o) and os.path.getmtime(o) > os.path.getmtime(src): return o
    cmd = A.command(src, group, o); i = cmd.index("-c"); r = subprocess.run(cmd[:i] + inc + ["-w"] + cmd[i:], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr[-3000:])
    return o
src = open(os.path.join(HERE, "testsdl.c")).read()
sdl = sum([["--redefine-sym", "SDL_%s=TS_%s" % (n, n)] for n in sorted(set(re.findall(r"\bTS_(\w+)\(", src)))], [])
objs = [cc("testsdl.c", "arm", ["-I", os.environ.get("KHR", SDL)]), cc("ge_testgame.c", "engine")]
for o in open(os.path.join(A.OUT, "link", "objs.txt")).read().split("\n"):
    red = []
    if re.search(r"/arm_\w+\.c\.o$", o): red = list(sdl)
    if o.endswith("/ge_main.cpp.o"): red = ["--redefine-sym", "gfx_picture=T_picture"]
    if red:
        n = os.path.join(W, os.path.basename(o))
        if not os.path.isfile(n) or os.path.getmtime(n) < max(os.path.getmtime(o), os.path.getmtime(os.path.join(HERE, "testsdl.c"))): subprocess.check_call(["arm-linux-gnueabihf-objcopy"] + red + [o, n])
        o = n
    objs.append(o)
shim = os.path.join(W, "gl_shim.o"); subprocess.check_call(["arm-linux-gnueabihf-objcopy"] + sdl + [os.path.join(A.OUT, "link", "gl_shim.o"), shim])
r = subprocess.run(A.ZIG + ["c++"] + A.TARGET + ["-o", out] + objs + [shim, os.path.join(SDL, "libSDL2.a"),
    "-Wl,--image-base=0x20000000", "-Wl,--gc-sections", "-L" + os.path.join(A.OUT, "link"), "-Wl,--no-as-needed", "-l:libmali.so.1", "-lm", "-lpthread", "-ldl", "-lrt"], capture_output=True, text=True)
if r.returncode: print(r.stderr[-4000:]); sys.exit(1)
print("linked", out)
