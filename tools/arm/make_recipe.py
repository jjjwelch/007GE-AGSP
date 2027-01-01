#!/usr/bin/env python3
"""make_recipe.py ROM PROGRAM OUTDIR -- the console's program for the AGSP Game Tool, without what the game's own tables in it share with the ROM.

The game's code is compiled from its source, and so are its tables (weapons, guards, menus ...), which are in the ROM too. Every run of 16 bytes or more that
is also in the ROM (as it is or in one of its packed blocks; in the N64's byte order, or with the bytes of a half word or a word in the ARM's) is taken out:
OUTDIR/ge007.template is the program with zeros there, OUTDIR/ge007.recipe says where each run comes from. tools/arm/ge_conv.py puts them back."""
import hashlib, json, os, re, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import ge_conv as G
K = 16

def main():
    rom = G.load_rom(sys.argv[1]); d = open(sys.argv[2], "rb").read(); out = sys.argv[3]; os.makedirs(out, exist_ok=True)
    at = [-1]
    for m in re.finditer(b"\x11\x72", rom):
        try:
            if len(G.unpack(rom, m.start())) >= 64: at.append(m.start())
        except (ValueError, zlib.error): pass
    src = {(a, w): G.ordered(G.unpack(rom, a), w) for a in at for w in (1, 2, 4)}; idx = {}
    for key, x in src.items():
        for i in range(0, len(x) - K + 1, 4):
            k = x[i:i + K]
            if k not in idx and len(set(k)) > 5: idx[k] = (key, i)
    runs, i, t = [], 0, bytearray(d)
    while i <= len(d) - K:
        h = idx.get(d[i:i + K])
        if not h: i += 1; continue
        (a, w), p = h; x = src[a, w]; n = K; end = runs[-1][0] + runs[-1][1] if runs else 0; b = i
        while i + n < len(d) and p + n < len(x) and d[i + n] == x[p + n]: n += 1
        while b > end and p > 0 and d[b - 1] == x[p - 1]: b -= 1; p -= 1; n += 1
        runs.append([b, n, a, w, p]); t[b:b + n] = bytes(n); i = b + n
    rec = {"sha1": hashlib.sha1(d).hexdigest(), "runs": runs}
    assert G.fill(bytes(t), rec, rom) == d
    open(os.path.join(out, "ge007.template"), "wb").write(t); open(os.path.join(out, "ge007.recipe"), "wb").write(zlib.compress(json.dumps(rec, separators=(",", ":")).encode(), 9))
    print("%d runs, %d bytes taken out" % (len(runs), sum(r[1] for r in runs)))

if __name__ == "__main__": main()
