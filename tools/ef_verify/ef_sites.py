# Checks every Engine Fixes AE patch site against the 1.7.104 image. The table holds the offsets used by Skyshim's AE build
# (ten of them were re-derived for 1.7.104; the rest are the upstream 1.6.1170 values, which match).
# 'DIFF' in the extent column only says the function changed size between 1.6.1170 and 1.7.104; the verdict column is what matters.
#  - extent: distance to the next known address in the Address Library, 1.6.1170 vs 1.7.104 (same -> the function very likely did not change)
#  - bytes at the site in the 1.7.104 image vs the instruction the patch expects to replace ('??' = any byte)
import os
import sys

import addrlib

L1170 = addrlib.Lib(os.path.join(addrlib.LIBDIR, 'versionlib-1-6-1170-0.bin'))
L104 = addrlib.Lib(os.path.join(addrlib.LIBDIR, 'versionlib-1-7-104-0.bin'))
IMG = addrlib.image('image_104.bin')

CALL = 'E8'
# (name, id, offset, kind, expected-bytes-or-size)
#   kind: call = write_call<5> (expects E8), pat = bytes expected at the site, size = replace_func / fill size (must fit in the function),
#         func = whole-function hook (inline hook or called function), data = data address
SITES = [
    ('animation_load_signed_crash (movsx->movzx)', 65232, 0xAA - 1, 'pat', '0F BF'),
    ('archery_downward_aiming', 44027, 0x445, 'call', None),
    ('bgskeywordform_load_crash Load', 14255, 0, 'func', None),
    ('bgskeywordform_load_crash SetOffsetChunk', 13985, 0, 'func', None),
    ('ambientspecular material nop x0x20', 107298, 0x8CF, 'show', None),
    ('ambientspecular geometry', 107300, 0x1293, 'pat', '41 F7 85 94 00 00 00 00 02 00 00'),
    ('ambientspecular constant', 390997, 0, 'data', None),
    ('shadowmap AccumulateShadowMap', 107602, 0, 'func', None),
    ('shadowmap GetRenderPasses_ShadowMapOrMask', 106517, 0x295, 'show', None),
    ('shadowmap ... return +0x802', 106517, 0x802, 'show', None),
    ('shadowmap ClearArrays', 106526, 0, 'func', None),
    ('shadowmap dtor', 106500, 0, 'func', None),
    ('shadowmap deleting dtor', 106534, 0, 'func', None),
    ('force_alpha_test SetupAndDrawPass', 107644, 0, 'func', None),
    ('parallax_bug', 107300, 0xB7F, 'pat', 'A9 00 1C 02 00 41 B9 01 00 00 00 41 0F 45 C9'),
    ('calendar_skipping 1', 13328, 0xE2, 'call', None),
    ('calendar_skipping 2', 36564, 0x266, 'call', None),
    ('calendar_skipping 3', 36566, 0x3A, 'call', None),
    ('calendar_skipping 4', 40445, 0x268, 'call', None),
    ('calendar_skipping 5', 40485, 0x78, 'call', None),
    ('cell_init', 18905, 0x114, 'call', None),
    ('climate_load 1', 26218, 0x1A0, 'call', None),
    ('climate_load 2', 35642, 0x241, 'call', None),
    ('create_armor_node', 15712, 0x51B, 'pat', '8B F7 4D 85 E4 74 ??'),
    ('create_armor_node skip target +0x21F', 15712, 0x51B + 0x21F, 'show', None),
    ('double_perk ApplyPerk', 23822, 0, 'func', None),
    ('double_perk RemoveBasePerks', 37704, 0, 'func', None),
    ('equip_shout', 38770, 0x13D, 'pat', '48 89 BD E8 01 00 00 48 85 FF 74 ??'),
    ('equip_shout SendEvent end +0x8A', 38770, 0x13D + 0x8A, 'show', None),
    ('esl_cell GetGroupBlockKey', 18885, 0, 'func', None),
    ('esl_cell GetGroupSubBlockKey', 18886, 0, 'func', None),
    ('facegen clear rbx (3 bytes)', 26918, 0x49, 'show', None),
    ('facegen', 26918, 0x4C, 'pat', '8B 43 24 0F 2F 35 ?? ?? ?? ??'),
    ('facegen skip target +0x3F3', 26918, 0x4C + 0x3F3, 'show', None),
    ('facegen constant', 186426, 0, 'data', None),
    ('gheap_leak nop x0x11', 87837, 0x4B, 'show', None),
    ('global_time 1 BookMenu', 51049, 0xC3E, 'rip', 410200),
    ('global_time 2 SleepWaitMenu', 52486, 0x1BE, 'rip', 410200),
    ('global_time 3', 50913, 0x3B, 'rip', 410200),
    ('global_time 4', 50913, 0x9D, 'rip', 410200),
    ('global_time 5', 50913, 0x1B6, 'rip', 410200),
    ('global_time 6', 50911, 0x264, 'rip', 410200),
    ('global_time 7', 50921, 0x13, 'rip', 410200),
    ('initialize_hit_data', 44001, 0x10, 'show', None),
    ('lip_sync 1', 16267, 0x27, 'jcc', None),
    ('lip_sync 2', 16267, 0x67, 'jcc', None),
    ('lip_sync 3', 16267, 0xF4, 'jcc', None),
    ('lip_sync 4', 16267, 0x126, 'jcc', None),
    ('memory_access snow hook', 107298, 0x6A6, 'pat', 'F3 0F 10 93 AC 00 00 00'),
    ('memory_access snow exit', 107298, 0x770, 'show', None),
    ('memory_access shadow dir light', 108496, 0x1BFD, 'pat', '4C 8B 8D 60 02 00 00'),
    ('mo5s_typo (MODS)', 14827, 0x8D - 2, 'pat', '4D 4F 44 53'),
    ('nitimecontroller LinkObject', 70811, 0, 'func', None),
    ('nitimecontroller', 72461, 0x2E0, 'pat', '49 8B 45 20 49 8B 7C 04 08 48 85 FF 0F 84'),
    ('nitimecontroller +0x5B', 72461, 0x2E0 + 0x5B, 'show', None),
    ('nitimecontroller +0x150', 72461, 0x2E0 + 0x150, 'show', None),
    ('null_process 1a', 38899, 0x6C, 'call', None),
    ('null_process 1b', 38899, 0x9C, 'call', None),
    ('null_process 2a', 47338, 0x47, 'call', None),
    ('null_process 2b', 47338, 0x56, 'call', None),
    ('perk_fragment_is_running', 21571, 0x22, 'call', None),
    ('precomputed_paths dtor', 30380, 0x348, 'call', None),
    ('precomputed_paths free', 30380, 0x355, 'call', None),
    ('saved_havok_data', 19535, 0x348, 'call', None),
    ('save_screenshots ProcessEvents (+0xA)', 35772, 0x1C6, 'show', None),
    ('save_screenshots MenuSave (call)', 36555, 0x5D5, 'call', None),
    ('save_screenshots dword', 403755, 0, 'data', None),
    ('save_screenshots ScreenshotJnz', 105674, 0x17D, 'pat', '40 84 FF 0F 85 ?? ?? ?? ?? 48 8B 8B F0 01 00 00 BE 2A 00 00 00 40 38 79 18'),
    ('save_screenshots RenderTargetHook_1', 105674, 0x294, 'pat', '44 8B C6 48 8B CB'),
    ('save_screenshots RenderTargetHook_2', 105674, 0x307, 'pat', '48 89 83 18 02 00 00'),
    ('save_screenshots OrigJnz target', 105674, 0x3B1, 'show', None),
    ('shadowscenenode', 106342, 0x16, 'pat', 'FF 50 18 84 C0'),
    ('texture_load ctor', 71015, 0, 'func', None),
    ('texture_load dtor', 71016, 0, 'func', None),
    ('texture_load LoadTextureFromStream', 77533, 0, 'func', None),
    ('torch_landscape', 17610, 0x530, 'call', None),
    ('tree_reflections', 527785, 0x35, 'pat', '74 ?? 0F BA EF 10'),
    ('vertical_look 1', 50914, 0x65, 'pat', 'F3 0F 59 1D ?? ?? ?? ??'),
    ('vertical_look 2', 33119, 0x99, 'pat', 'F3 0F 59 1D ?? ?? ?? ??'),
    ('vertical_look 3', 50770, 0x99, 'pat', 'F3 0F 59 1D ?? ?? ?? ??'),
    ('weapon_block_scaling (0x17 bytes)', 44014, 0x3A2, 'show', None),
    ('chargen_precache', 52369, 0x19A, 'size', None),
    ('chargen_precache clear', 52381, 0x8A, 'size', None),
    ('enable_achievements', 441528, 0x6E, 'size', None),
    ('form_caching GetFormByNumericId', 14617, 0x9E, 'size', None),
    ('form_caching RemoveAt', 14710, 0, 'func', None),
    ('form_caching SetAt 1', 14593, 0x2B0, 'call', None),
    ('form_caching SetAt 2', 14593, 0x301, 'call', None),
    ('form_caching SetAt 3', 14666, 0xFE, 'call', None),
    ('form_caching ClearData', 13754, 0, 'func', None),
    ('form_caching InitializeFormDataStructures', 14669, 0, 'func', None),
    ('regular_quicksaves save', 52251, 0x68, 'show', None),
    ('regular_quicksaves load', 52251, 0x9B, 'show', None),
    ('safe_exit', 36544, 0x1AE, 'call', None),
    ('save_added_sound_categories Unlock', 75944, 0, 'func', None),
    ('save_game_max_size 1', 109378, 0x17, 'pat', '00 00 00 04'),
    ('save_game_max_size 2', 109355, 0x20B, 'pat', '00 00 00 04'),
    ('save_game_max_size 3', 36095, 0x1, 'pat', '00 00 00 04'),
    ('scrolling pov 1', 50730, 0x43, 'jcc', None),
    ('scrolling pov 2', 50906, 0x1F7, 'jcc', None),
    ('sleep_wait_time', 52486, 0x1D0, 'pat', '0F 2F 05 ?? ?? ?? ??'),
    ('tree_lod UpdateBlockVisibility', 31660, 0x2C5, 'size', None),
    ('tree_lod Float2Half', 76217, 0, 'func', None),
    ('waterflow main loop', 36564, 0x26B, 'pat', '8B 15 ?? ?? ?? ??'),
    ('waterflow water shader (+0xE)', 107363, 0x4BC, 'show', None),
    ('waterflow ApplicationRunTime', 410201, 0, 'data', None),
    ('memory AutoScrapBuffer ctor', 68108, 0x7B, 'size', None),
    ('memory AutoScrapBuffer dtor', 68109, 0x54, 'size', None),
    ('memory Allocate', 68115, 0x248, 'size', None),
    ('memory Reallocate', 68116, 0x1F6, 'size', None),
    ('memory Deallocate', 68117, 0x114, 'size', None),
    ('memory Size', 68100, 0x156, 'size', None),
    ('memory StubInit', 68121, 0x1A7, 'size', None),
    ('memory initFence', 400190, 0, 'data', None),
    ('scrapheap Clean', 68152, 0xBA, 'size', None),
    ('scrapheap ClearKeepPages', 68151, 0x8, 'size', None),
    ('scrapheap InsertFreeBlock', 68155, 0xF6, 'size', None),
    ('scrapheap RemoveFreeBlock', 68156, 0x185, 'size', None),
    ('scrapheap SetKeepPages', 68150, 0x4, 'size', None),
    ('scrapheap dtor', 68143, 0x32, 'size', None),
    ('scrapheap Allocate', 68144, 0x5E7, 'size', None),
    ('scrapheap Deallocate', 68146, 0x13E, 'size', None),
    ('scrapheap Ctor', 68142, 0x13A, 'size', None),
    ('scaleform_allocator', 82323, 0x16C, 'call', None),
    ('renderpass Allocate', 107497, 0xF9, 'size', None),
    ('renderpass Deallocate', 107498, 0x68, 'size', None),
    ('renderpass SetLights', 107490, 0x69, 'size', None),
    ('renderpass Init', 107500, 0x1BF, 'size', None),
    ('renderpass Kill', 107501, 0xAB, 'size', None),
    ('renderpass Clear', 107502, 0x16B, 'size', None),
    ('havok', 77856, 0x61, 'call', None),
]


def match(off, pattern):
    toks = pattern.split()
    for k, t in enumerate(toks):
        if t != '??' and IMG[off + k] != int(t, 16):
            return False
    return True


def main():
    show_all = len(sys.argv) > 1 and sys.argv[1] == 'all'
    ok = bad = 0
    for name, i, offset, kind, arg in SITES:
        o104 = L104.off(i)
        o1170 = L1170.off(i)
        if o104 is None:
            print('MISSING-ID  %-44s id %d not in 1.7.104' % (name, i)); bad += 1
            continue
        g104 = L104.gap(i)
        g1170 = L1170.gap(i) if o1170 is not None else None
        same = (g104 == g1170)
        site = o104 + offset
        raw = addrlib.hexs(IMG[site:site + 16])
        verdict = ''
        if kind == 'call':
            verdict = 'OK' if IMG[site] == 0xE8 else 'NOT-A-CALL'
            if IMG[site] == 0xE8:
                import struct
                tgt = site + 5 + struct.unpack_from('<i', IMG, site + 1)[0]
                raw = 'E8 -> +0x%X' % tgt
        elif kind == 'pat':
            verdict = 'OK' if match(site, arg) else 'PATTERN-DIFFERS (expected %s)' % arg
        elif kind == 'jcc':
            verdict = 'OK' if 0x70 <= IMG[site] <= 0x7F else 'NOT-A-SHORT-JCC'
        elif kind == 'rip':
            import struct
            tgt = site + 8 + struct.unpack_from('<i', IMG, site + 4)[0]
            verdict = 'rip-> +0x%X (new target id %d = +0x%X)' % (tgt, arg, L104.off(arg) or 0)
        elif kind == 'size':
            verdict = 'OK' if offset <= g104 else 'SIZE-TOO-BIG'
            site = o104
            raw = 'size 0x%X  extent 1170=0x%X 104=0x%X' % (offset, g1170 or 0, g104 or 0)
        elif kind in ('func', 'data', 'show'):
            verdict = '-'
        flag = 'same' if same else 'DIFF(1170=0x%X 104=0x%X)' % (g1170 or 0, g104 or 0)
        if kind == 'data':
            flag = ''
        good = verdict in ('OK', '-') or verdict.startswith('rip')
        if good and (same or kind == 'data'):
            ok += 1
        else:
            bad += 1
        if show_all or not (good and (same or kind == 'data')) or kind in ('show', 'rip'):
            print('%-9s %-46s id %6d+0x%-4X %-28s | %s | %s' % (kind, name, i, offset if kind != 'size' else 0, flag, verdict, raw))
    print('summary: %d sites clean, %d need review' % (ok, bad))


main()
