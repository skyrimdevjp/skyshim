# Disassembles ranges of a dumped image (file offset == RVA) with llvm-objdump.
# usage: py dis.py <104|597> <id or 0xRVA>:<from>:<to> ...      (from/to are offsets from the id's address, hex)
import os
import struct
import subprocess
import sys

import addrlib

OBJDUMP = r'D:\vs2026\VC\Tools\Llvm\x64\bin\llvm-objdump.exe'
VERS = {
    '104': ('image_104.bin', 'versionlib-1-7-104-0.bin'),
    '597': ('image_597.bin', 'version-1-5-97-0.bin'),
}


def fixed_pe(name):
    """Writes a copy whose section headers point at file offset == RVA, so that tools can read the dump as a PE file."""
    src = os.path.join(addrlib.SCRATCH, name)
    dst = src + '.pe.exe'
    if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
        return dst
    data = bytearray(open(src, 'rb').read())
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    opt = struct.unpack_from('<H', data, pe + 20)[0]
    sec = pe + 24 + opt
    for k in range(nsec):
        h = sec + 40 * k
        vsize, vaddr = struct.unpack_from('<II', data, h + 8)
        struct.pack_into('<II', data, h + 16, (vsize + 0xFFF) & ~0xFFF, vaddr)  # SizeOfRawData, PointerToRawData
    open(dst, 'wb').write(data)
    return dst


def image_base(path):
    with open(path, 'rb') as f:
        head = f.read(0x1000)
    pe = struct.unpack_from('<I', head, 0x3C)[0]
    return struct.unpack_from('<Q', head, pe + 24 + 24)[0]


def main():
    ver = sys.argv[1]
    img, libname = VERS[ver]
    lib = addrlib.Lib(os.path.join(addrlib.LIBDIR, libname))
    pe = fixed_pe(img)
    ib = image_base(pe)
    for spec in sys.argv[2:]:
        ident, a, b = spec.split(':')
        base = int(ident, 16) if ident.startswith('0x') else lib.off(int(ident))
        start = ib + base + int(a, 16)
        stop = ib + base + int(b, 16)
        print('=== %s %s  [%s+0x%X .. +0x%X)  rva 0x%X' % (ver, ident, ident, int(a, 16), int(b, 16), base + int(a, 16)))
        out = subprocess.run([OBJDUMP, '-d', '--x86-asm-syntax=intel', '--start-address=0x%X' % start, '--stop-address=0x%X' % stop, pe], capture_output=True, text=True).stdout
        for line in out.splitlines():
            line = line.strip()
            if not line or ':' not in line or line.startswith('Disassembly') or 'file format' in line:
                continue
            addr, rest = line.split(':', 1)
            try:
                rel = int(addr, 16) - ib - base
            except ValueError:
                continue
            print('  +0x%-5X %s' % (rel, rest.strip()))


main()
