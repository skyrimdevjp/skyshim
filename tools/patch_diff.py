"""SKYSHIM_DUMP_MEMORY で取った 2 回分のメモリを比べ、書き換えられたコードと定数を Address Library の ID で一覧にする。

使い方: python patch_diff.py <Address Library の .bin> <元のフォルダ> <比べるフォルダ>
書き換え先の住所と、飛び先(どの DLL か、中継コードか、その中継コードの行き先)だけを出す。
"""
import bisect
import importlib.util
import os
import struct
import sys

spec = importlib.util.spec_from_file_location('addrlib', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ef_verify', 'addrlib.py'))
addrlib = importlib.util.module_from_spec(spec)
spec.loader.exec_module(addrlib)


class Dump:
    def __init__(self, folder):
        self.modules, self.regions = [], []
        for line in open(os.path.join(folder, 'index.txt')):
            kind, base, size, *name = line.split(maxsplit=3)
            base, size = int(base, 16), int(size, 16)
            if kind == 'module':
                self.modules.append((base, size, name[0].strip()))
            else:
                self.regions.append((base, open(os.path.join(folder, f'region_{base:x}.bin'), 'rb').read()))
        self.exe = bytearray(open(os.path.join(folder, 'exe.bin'), 'rb').read())
        self.base = self.modules[0][0]

    def read(self, address, size):
        if self.base <= address < self.base + len(self.exe):
            return bytes(self.exe[address - self.base:address - self.base + size])
        for base, data in self.regions:
            if base <= address < base + len(data):
                return data[address - base:address - base + size]
        return b''

    def where(self, address):
        for base, size, name in self.modules:
            if base <= address < base + size:
                return f'{name}+0x{address - base:X}'
        for base, _ in self.regions:
            if base <= address < base + len(_):
                return f'stub 0x{address:X}'
        return None

    def follow(self, address):
        """中継コードの jmp [rip+x] / jmp rel32 を、行き先まで追う。"""
        text = self.where(address)
        for _ in range(4):
            if not text or not text.startswith('stub'):
                break
            code = self.read(address, 16)
            if code[:2] == b'\xff\x25':
                address = struct.unpack('<Q', self.read(address + 6 + struct.unpack('<i', code[2:6])[0], 8))[0]
            elif code[:1] == b'\xe9':
                address = address + 5 + struct.unpack('<i', code[1:5])[0]
            else:
                text += ' code ' + self.read(address, 32).hex(' ')
                break
            text += ' -> ' + (self.where(address) or hex(address))
        return text


def same_target(old, new, start, end):
    """違いが、同じ行き先を指す 8 バイトの値(DLL や中継コードの置き場所が、起動ごとに変わっただけ)なら True。"""
    def final(dump, value):
        text = dump.follow(value)
        return text and text.split(' -> ')[-1].split(' code ')[-1]
    i = start
    while i < end:
        if old.exe[i] == new.exe[i]:
            i += 1
            continue
        for p in range(i - 7, i + 1):
            a, b = (final(d, struct.unpack('<Q', d.exe[p:p + 8])[0]) for d in (old, new))
            if a and a == b:
                i = p + 8
                break
        else:
            return False
    return True


def sections(exe):
    pe = struct.unpack_from('<I', exe, 0x3C)[0]
    count, opt = struct.unpack_from('<H', exe, pe + 6)[0], struct.unpack_from('<H', exe, pe + 20)[0]
    for i in range(count):
        at = pe + 24 + opt + i * 40
        name = bytes(exe[at:at + 8]).rstrip(b'\0').decode()
        size, rva = struct.unpack_from('<II', exe, at + 8)
        flags = struct.unpack_from('<I', exe, at + 36)[0]
        yield name, rva, size, bool(flags & 0x80000000)


def main():
    lib, old, new = addrlib.load(sys.argv[1]), Dump(sys.argv[2]), Dump(sys.argv[3])
    if old.base != new.base:
        sys.exit('the two runs have different image bases')
    ids = sorted((rva, i) for i, rva in lib.items())
    starts = [r for r, _ in ids]
    for name, rva, size, writable in sections(new.exe):
        if writable:
            continue  # 変数は、起動のたびに変わる
        a, b = old.exe[rva:rva + size], new.exe[rva:rva + size]
        at, total = 0, 0
        runs = []
        for page in range(0, size, 4096):
            if a[page:page + 4096] == b[page:page + 4096]:
                continue
            for i in range(page, min(page + 4096, size)):
                if a[i] != b[i]:
                    if runs and i - runs[-1][1] <= 8:
                        runs[-1][1] = i
                    else:
                        runs.append([i, i])
        moved = [r for r in runs if same_target(old, new, rva + r[0], rva + r[1] + 1)]
        runs = [r for r in runs if r not in moved]
        if runs or moved:
            print(f'== {name}: {len(runs)} changed places ({len(moved)} more only follow a moved DLL or stub)')
        for first, last in runs:
            start = rva + first
            if name != '.text':
                start &= ~7
            k = bisect.bisect_right(starts, start) - 1
            label = f'{ids[k][1]} +0x{start - ids[k][0]:X}'
            before, after = bytes(old.exe[start:rva + last + 1]), bytes(new.exe[start:rva + last + 1])
            targets = []
            # 書き換えが飛び先の 4 バイトだけのこともあるので、少し前から E8 / E9 / FF 15 / FF 25 を探す
            for p in range(start - 4, rva + last + 1):
                code = new.exe[p:p + 6]
                if p <= start and code[0] in (0xE8, 0xE9):
                    t = new.follow(new.base + p + 5 + struct.unpack('<i', code[1:5])[0])
                elif p <= start and code[0] == 0xFF and code[1] in (0x15, 0x25):
                    slot = new.read(new.base + p + 6 + struct.unpack('<i', code[2:6])[0], 8)
                    t = new.follow(struct.unpack('<Q', slot)[0]) if len(slot) == 8 else None
                else:
                    continue
                if t and not t.startswith('SkyrimSE.exe'):
                    targets.append(f'{code[0]:02X} at +0x{p - ids[k][0]:X} -> {t}')
            if name != '.text' and len(after) >= 5:
                t = new.follow(struct.unpack('<Q', new.exe[start:start + 8])[0])
                if t:
                    targets.append('pointer -> ' + t)
            print(f'{label:18} rva 0x{start:X}  {before.hex(" ")}  =>  {after.hex(" ")}')
            for t in targets:
                print('                      ' + t)


main()
