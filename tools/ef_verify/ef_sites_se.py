# Checks the Engine Fixes SE (1.5.97) patch sites against the dumped 1.5.97 image (image_597.bin).
# Upstream's SE values were trusted until 2026-10-06, when a review found InitializeHitDataNullPtrCrash pointing at the wrong
# function (id 44001 instead of 42832). Each row: the instruction the patch expects to replace, at the SE id + offset.
import os
import struct

import addrlib

L = addrlib.Lib(os.path.join(addrlib.LIBDIR, 'version-1-5-97-0.bin'))
IMG = addrlib.image('image_597.bin')

SITES = [
    ('animation_load_signed_crash (movsx)', 64198, 0x91 - 1, 'pat', '0F BF'),
    ('archery_downward_aiming', 42852, 0x3E9, 'call', None),
    ('ambientspecular geometry', 100565, 0xBAD, 'pat', '41 F7 85 94 00 00 00 00 02 00 00'),
    ('parallax_bug', 100565, 0x577, 'pat', '25 00 1C 02 00 41 0F 45 D0'),
    ('shadowmap GetRenderPasses', 99872, 0x291, 'pat', '?? ?? ?? ?? ??'),
    ('calendar 1', 13183, 0xE2, 'call', None), ('calendar 2', 35565, 0x24D, 'call', None), ('calendar 3', 35567, 0x3A, 'call', None),
    ('calendar 4', 39373, 0x2B1, 'call', None), ('calendar 5', 39410, 0x78, 'call', None),
    ('cell_init', 18474, 0x110, 'call', None),
    ('climate 1', 25675, 0x124, 'call', None), ('climate 2', 34736, 0x100, 'call', None),
    ('create_armor_node', 15535, 0x588, 'pat', '8B F3 4D 85 E4'),
    ('equip_shout', 37821, 0x17A, 'pat', '49 89 BE E0 01 00 00 48 85 FF'),
    ('facegen', 26343, 0x4C, 'pat', '8B 43 24 0F 2F 35'),
    ('facegen clear rbx', 26343, 0x49, 'pat', '49 8B DF'),
    ('initialize_hit_data (fixed id 42832)', 42832, 0xE, 'pat', '4D 8B F9 49 8B E8'),
    ('initialize_hit_data (upstream id 44001)', 44001, 0xE, 'pat', '4D 8B F9 49 8B E8'),
    ('lip_sync 1', 16023, 0x1E, 'jcc', None), ('lip_sync 2', 16023, 0x3A, 'jcc', None),
    ('lip_sync 3', 16023, 0x9A, 'jcc', None), ('lip_sync 4', 16023, 0xD8, 'jcc', None),
    ('memory_access snow', 100563, 0x4E0, 'pat', 'F3 0F 10 93 AC 00 00 00'),
    ('memory_access shadow light', 101499, 0x1AFD, 'pat', '4C 8B 8D 80 02 00 00'),
    ('mo5s_typo (MODS)', 14653, 0x83 - 2, 'pat', '4D 4F 44 53'),
    ('nitimecontroller', 70880, 0x2F0, 'pat', '49 8B 44 24 20 48 8B 5C 28 08'),
    ('null_process 1a', 37943, 0x6C, 'call', None), ('null_process 1b', 37943, 0x9C, 'call', None),
    ('null_process 2a', 46074, 0x47, 'call', None), ('null_process 2b', 46074, 0x56, 'call', None),
    ('perk_fragment', 21119, 0x22, 'call', None),
    ('precomputed dtor', 29531, 0x328, 'call', None), ('precomputed free', 29531, 0x335, 'call', None),
    ('saved_havok', 19133, 0x33F, 'call', None),
    ('screenshots MenuSave', 35556, 0x56A, 'call', None),
    ('screenshots ScreenshotJnz', 99023, 0x23A, 'pat', '40 84 FF 0F 85'),
    ('screenshots RenderTargetHook_1', 99023, 0x365, 'pat', '41 B9 4B 00 00 00 44 8B C7'),
    ('screenshots RenderTargetHook_2', 99023, 0x3EA, 'pat', '48 89 85 18 02 00 00'),
    ('shadowscenenode', 99708, 0x16, 'pat', 'FF 50 18 84 C0'),
    ('torch', 17208, 0x52D, 'call', None),
    ('tree_reflections', 100771, 0x37, 'pat', '74 ?? 0F BA EF 10'),
    ('vertical_look 1', 49978, 0x71, 'pat', 'F3 0F 10 25 ?? ?? ?? ?? 0F 28 DC'),
    ('vertical_look 2', 32370, 0x5F, 'pat', 'F3 0F 10 25 ?? ?? ?? ?? 0F 28 DC'),
    ('vertical_look 3', 49839, 0x5F, 'pat', 'F3 0F 10 25 ?? ?? ?? ?? 0F 28 DC'),
    ('form SetAt 1', 14438, 0x1DE, 'call', None), ('form SetAt 2', 14438, 0x214, 'call', None),
    ('form SetAt 3', 14508, 0x16C, 'call', None), ('form SetAt 4', 14508, 0x1A2, 'call', None),
    ('safe_exit', 35545, 0x35, 'call', None),
    ('save_game_max_size 1', 101985, 0x11, 'pat', '00 00 00 04'),
    ('save_game_max_size 2', 101962, 0x14B, 'pat', '00 00 00 04'),
    ('save_game_max_size 3', 35203, 0x1, 'pat', '00 00 00 04'),
    ('scrolling pov 1', 49800, 0x43, 'jcc', None), ('scrolling pov 2', 49970, 0x1E8, 'jcc', None),
    ('sleep_wait_time', 51614, 0x1CE, 'pat', '0F 2F 05'),
    ('waterflow main loop', 35565, 0x252, 'pat', '8B 15'),
    ('waterflow water shader', 100602, 0x4A9, 'pat', 'F3 0F 10 0D ?? ?? ?? ?? F3 0F 11 4C 82 0C'),
    ('scaleform', 80300, 0xED, 'call', None),
    ('havok', 76023, 0x66, 'call', None),
]


def match(off, pattern):
    return all(t == '??' or IMG[off + k] == int(t, 16) for k, t in enumerate(pattern.split()))


bad = 0
for name, i, off, kind, arg in SITES:
    site = L.off(i) + off
    if kind == 'call':
        ok = IMG[site] == 0xE8
    elif kind == 'jcc':
        ok = 0x70 <= IMG[site] <= 0x7F
    else:
        ok = match(site, arg)
    if not ok:
        bad += 1
    print('%-4s %-42s id %6d +0x%-5X %s' % ('OK' if ok else 'BAD', name, i, off, addrlib.hexs(IMG[site:site + 12])))
print('%d site(s) do not match' % bad)
