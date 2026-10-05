# Second pass: (1) function lengths from .pdata of the 1.7.104 image vs the sizes Engine Fixes fills / replaces,
# (2) for every call-site hook, the callee on 1.5.97 (SE id) and on 1.7.104 (AE id), and whether CommonLib knows that pair.
import os
import re
import struct
import subprocess

import addrlib

L104 = addrlib.Lib(os.path.join(addrlib.LIBDIR, 'versionlib-1-7-104-0.bin'))
L597 = addrlib.Lib(os.path.join(addrlib.LIBDIR, 'version-1-5-97-0.bin'))
I104 = addrlib.image('image_104.bin')
I597 = addrlib.image('image_597.bin')
REV104 = {}
for i, o in L104.map.items():
    REV104.setdefault(o, i)
REV597 = {}
for i, o in L597.map.items():
    REV597.setdefault(o, i)


def pdata(img):
    pe = struct.unpack_from('<I', img, 0x3C)[0]
    opt = pe + 24
    rva, size = struct.unpack_from('<II', img, opt + 112 + 8 * 3)  # exception directory
    out = {}
    for k in range(size // 12):
        b, e, _ = struct.unpack_from('<III', img, rva + 12 * k)
        if b:
            out[b] = e
    return out


PD104 = pdata(I104)

SIZES = [
    ('chargen_precache', 52369, 0x19A), ('chargen_precache clear', 52381, 0x8A), ('enable_achievements', 441528, 0x6E),
    ('form_caching GetFormByNumericId', 14617, 0x9E), ('tree_lod UpdateBlockVisibility', 31660, 0x2C5),
    ('memory AutoScrapBuffer ctor', 68108, 0x7B), ('memory AutoScrapBuffer dtor', 68109, 0x54), ('memory Allocate', 68115, 0x248),
    ('memory Reallocate', 68116, 0x1F6), ('memory Deallocate', 68117, 0x114), ('memory Size', 68100, 0x156), ('memory StubInit', 68121, 0x1A7),
    ('scrapheap Clean', 68152, 0xBA), ('scrapheap ClearKeepPages', 68151, 0x8), ('scrapheap InsertFreeBlock', 68155, 0xF6),
    ('scrapheap RemoveFreeBlock', 68156, 0x185), ('scrapheap SetKeepPages', 68150, 0x4), ('scrapheap dtor', 68143, 0x32),
    ('scrapheap Allocate', 68144, 0x5E7), ('scrapheap Deallocate', 68146, 0x13E), ('scrapheap Ctor', 68142, 0x13A),
    ('renderpass Allocate', 107497, 0xF9), ('renderpass Deallocate', 107498, 0x68), ('renderpass SetLights', 107490, 0x69),
    ('renderpass Init', 107500, 0x1BF), ('renderpass Kill', 107501, 0xAB), ('renderpass Clear', 107502, 0x16B),
]

# (name, SE id, SE offset, AE id, AE offset on 1.7.104)
CALLS = [
    ('archery', 42852, 0x3E9, 44027, None),
    ('calendar 1', 13183, 0xE2, 13328, 0xE2), ('calendar 2', 35565, 0x24D, 36564, 0x266), ('calendar 3', 35567, 0x3A, 36566, 0x3A),
    ('calendar 4', 39373, 0x2B1, 40445, 0x268), ('calendar 5', 39410, 0x78, 40485, 0x78),
    ('cell_init', 18474, 0x110, 18905, 0x114),
    ('climate 1', 25675, 0x124, 26218, 0x1A0), ('climate 2', 34736, 0x100, 35642, 0x241),
    ('null_process 1a', 37943, 0x6C, 38899, 0x6C), ('null_process 1b', 37943, 0x9C, 38899, 0x9C),
    ('null_process 2a', 46074, 0x47, 47338, 0x47), ('null_process 2b', 46074, 0x56, 47338, 0x56),
    ('perk_fragment', 21119, 0x22, 21571, 0x22),
    ('precomputed dtor', 29531, 0x328, 30380, 0x348), ('precomputed free', 29531, 0x335, 30380, 0x355),
    ('saved_havok', 19133, 0x33F, 19535, 0x348),
    ('screenshots MenuSave', 35556, 0x56A, 36555, 0x5D5),
    ('torch', 17208, 0x52D, 17610, 0x530),
    ('form SetAt 1', 14438, 0x1DE, 14593, 0x2B0), ('form SetAt 2', 14438, 0x214, 14593, 0x301), ('form SetAt 3', 14508, 0x16C, 14666, 0xFE), ('form SetAt 4(SE only)', 14508, 0x1A2, None, None),
    ('safe_exit', 35545, 0x35, 36544, 0x1AE),
    ('scaleform', 80300, 0xED, 82323, None),
    ('havok', 76023, 0x66, 77856, 0x61),
]


def callee(img, lib, rev, i, off):
    p = lib.off(i) + off
    if img[p] != 0xE8:
        return None, 'not a call (%s)' % addrlib.hexs(img[p:p + 5])
    t = p + 5 + struct.unpack_from('<i', img, p + 1)[0]
    return rev.get(t), 'rva 0x%X' % t


def known_pair(se, ae):
    root = r'E:\work\work_skyrim\独自SKSE\skyshim\third_party\CommonLibSSE-NG-MIT'
    pat = r'\(\s*%d\s*,\s*%d\s*\)' % (se, ae)
    r = subprocess.run(['grep', '-rlE', pat, root + '/src', root + '/include'], capture_output=True, text=True)
    files = [os.path.basename(x) for x in r.stdout.split()]
    return files[:2]


print('--- sizes: Engine Fixes size (for 1.6.1170) vs function length in .pdata of 1.7.104')
for name, i, size in SIZES:
    o = L104.off(i)
    end = PD104.get(o)
    length = (end - o) if end else None
    note = 'no .pdata entry (leaf)' if length is None else ('EQUAL' if length == size else ('ok, shorter fill' if size < length else 'TOO BIG'))
    print('  %-34s id %6d  size 0x%-4X pdata %-8s %s' % (name, i, size, ('0x%X' % length) if length else '-', note))

print('--- call sites: callee on 1.5.97 (SE id) / on 1.7.104 (AE id)')
for name, se, seoff, ae, aeoff in CALLS:
    s, sn = callee(I597, L597, REV597, se, seoff)
    if ae is None or aeoff is None:
        print('  %-22s SE %d+0x%X -> id %s (%s) | AE ?' % (name, se, seoff, s, sn))
        continue
    a, an = callee(I104, L104, REV104, ae, aeoff)
    pair = known_pair(s, a) if (s and a) else []
    print('  %-22s SE %d+0x%X -> id %s | AE %d+0x%X -> id %s (%s) | CommonLib pair: %s' % (name, se, seoff, s, ae, aeoff, a, an, ', '.join(pair) if pair else '-'))
