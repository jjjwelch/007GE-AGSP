#!/bin/bash
# run.sh BIN NAME SECONDS -- one run of a link_test.py program under qemu-arm, in $RUNS/NAME (default /dev/shm/ge/run): ge007.log, out.txt, shots/.
# HD=1: with the finer textures (data/ge007hd.dat). INI="a=1 b=2" lines of ge007.ini; SAVE=a save (ge007.eep) to start from; SB_*: testsdl.c, ge_testgame.c. T=n: that many lines of the output are shown.
# QEMU_LD_PREFIX: an ARM hard-float root with Mesa (Ubuntu's armhf libegl1 libegl-mesa0 libgles2 libgl1-mesa-dri unpacked).
r=${RUNS:-/dev/shm/ge/run}/$2; here=$(cd "$(dirname "$0")/../../.." && pwd)
mkdir -p "$r/shots"; find "$r/shots" -type f -delete 2>/dev/null; rm -f "$r/ge007.log" "$r/prof.txt" "$r/ge007.eep"
cp "$1" "$r/ge007.arm"; ln -sfn "${DATA:-$here/data}/007xb_assets.dat" "$r/ge007.dat"
[ -n "$HD" ] && ln -sfn "$here/data/ge007hd.dat" "$r/ge007hd.dat" || rm -f "$r/ge007hd.dat"
[ -n "$SAVE" ] && cp "$SAVE" "$r/ge007.eep"
{ for k in $INI; do echo "$k"; done; echo "testclock=${CLOCK:-1}"; } > "$r/ge007.ini"
so=$here/build-arm/stub/libasound.so.2; src=$here/tools/arm/test/alsastub.c; mkdir -p "$here/build-arm/stub"
[ "$so" -nt "$src" ] || python3 -m ziglang cc -target arm-linux-gnueabihf.2.29 -mcpu=cortex_a7 -O1 -w -shared -Wl,-soname,libasound.so.2 -o "$so" "$src"
cp -f "$here/build-arm/link/libmali.so.1" "$here/build-arm/stub/"
cd "$r" || exit 1
export QEMU_LD_PREFIX=${QEMU_LD_PREFIX:-/root/arm/root} LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=${GALLIUM_DRIVER:-softpipe} SB_SHOTDIR=shots
timeout -s KILL "$3" qemu-arm -E LD_LIBRARY_PATH="$here/build-arm/stub" ./ge007.arm > out.txt 2>&1; echo "$2 rc $?"
{ grep -a -i "crash\|DROPPED\|shader:\|stopped\|what is" ge007.log; grep -a "TEST:" out.txt ge007.log; } | tail -"${T:-6}"
