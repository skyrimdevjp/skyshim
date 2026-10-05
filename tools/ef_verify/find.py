# Helpers for locating patch sites in a dumped image.
#   py find.py <104|597> pat   <id|all> "<hex pattern, ?? = any>"      -> offsets inside the function (or RVAs in .text for 'all')
#   py find.py <104|597> calls <id> [from] [to]                         -> E8 calls in the function with the callee's id
#   py find.py <104|597> rip   <id> <offset> <insn length>              -> target of a rip-relative operand whose disp32 ends the instruction
import os
import struct
import sys

import addrlib

VERS = {
    '104': ('image_104.bin', 'versionlib-1-7-104-0.bin'),
    '597': ('image_597.bin', 'version-1-5-97-0.bin'),
}


def main():
    ver, cmd = sys.argv[1], sys.argv[2]
    img = addrlib.image(VERS[ver][0])
    lib = addrlib.Lib(os.path.join(addrlib.LIBDIR, VERS[ver][1]))
    rev = {}
    for i, o in lib.map.items():
        rev.setdefault(o, i)
    if cmd == 'pat':
        toks = sys.argv[4].split()
        if sys.argv[3] == 'all':
            start, end, base = 0x1000, 0x17C7000 if ver == '104' else 0x1600000, 0
        else:
            i = int(sys.argv[3])
            base = lib.off(i)
            start, end = base, base + lib.gap(i)
        first = [k for k, t in enumerate(toks) if t != '??']
        anchor = bytes(int(toks[k], 16) for k in range(first[0], len(toks)) if all(toks[j] != '??' for j in range(first[0], k + 1)))
        pos = start
        hits = []
        while True:
            pos = img.find(anchor, pos, end)
            if pos < 0:
                break
            s = pos - first[0]
            if all(t == '??' or img[s + k] == int(t, 16) for k, t in enumerate(toks)):
                hits.append(s)
            pos += 1
        for s in hits[:40]:
            print('  hit at +0x%X (rva 0x%X): %s' % (s - base, s, addrlib.hexs(img[s:s + len(toks) + 4])))
        print('  %d hit(s)' % len(hits))
    elif cmd == 'calls':
        i = int(sys.argv[3])
        base = lib.off(i)
        lo = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0
        hi = int(sys.argv[5], 16) if len(sys.argv) > 5 else lib.gap(i)
        for p in range(base + lo, base + hi):
            if img[p] == 0xE8:
                tgt = p + 5 + struct.unpack_from('<i', img, p + 1)[0]
                if tgt in rev:
                    print('  +0x%X call id %d (rva 0x%X)' % (p - base, rev[tgt], tgt))
    elif cmd == 'rip':
        i, off, n = int(sys.argv[3]), int(sys.argv[4], 16), int(sys.argv[5])
        p = lib.off(i) + off
        tgt = p + n + struct.unpack_from('<i', img, p + n - 4)[0]
        print('  id %d +0x%X: %s -> rva 0x%X (id %s)' % (i, off, addrlib.hexs(img[p:p + n]), tgt, rev.get(tgt, '?')))


main()
