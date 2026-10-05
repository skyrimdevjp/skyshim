# Address Library readers (format 1/2: delta-encoded pairs; format 5: header + uint32 table) and helpers.
import bisect
import os
import struct

# Folders: the Address Library .bin files, and the dumped images (image_104.bin / image_597.bin made with SKYSHIM_DUMP_IMAGE).
LIBDIR = os.environ.get('SKYSHIM_ADDRLIB_DIR', 'E:/work/work_skyrim/mod_se/mods/0000(system)Address Library All in One/SKSE/Plugins')
SCRATCH = os.environ.get('SKYSHIM_IMAGE_DIR', '.')


def load(path):
    """Returns dict id -> offset (RVA)."""
    with open(path, 'rb') as f:
        data = f.read()
    fmt = struct.unpack_from('<i', data, 0)[0]
    if fmt in (1, 2):
        pos = 4 + 16
        name_len = struct.unpack_from('<i', data, pos)[0]
        pos += 4 + name_len
        ptr_size, count = struct.unpack_from('<ii', data, pos)
        pos += 8
        out = {}
        prev_id = 0
        prev_off = 0
        for _ in range(count):
            t = data[pos]
            pos += 1
            lo = t & 7
            hi = t >> 4
            if lo == 0:
                i = struct.unpack_from('<Q', data, pos)[0]; pos += 8
            elif lo == 1:
                i = prev_id + 1
            elif lo == 2:
                i = prev_id + data[pos]; pos += 1
            elif lo == 3:
                i = prev_id - data[pos]; pos += 1
            elif lo == 4:
                i = prev_id + struct.unpack_from('<H', data, pos)[0]; pos += 2
            elif lo == 5:
                i = prev_id - struct.unpack_from('<H', data, pos)[0]; pos += 2
            elif lo == 6:
                i = struct.unpack_from('<H', data, pos)[0]; pos += 2
            else:
                i = struct.unpack_from('<I', data, pos)[0]; pos += 4
            basis = prev_off // ptr_size if (hi & 8) else prev_off
            h = hi & 7
            if h == 0:
                o = struct.unpack_from('<Q', data, pos)[0]; pos += 8
            elif h == 1:
                o = basis + 1
            elif h == 2:
                o = basis + data[pos]; pos += 1
            elif h == 3:
                o = basis - data[pos]; pos += 1
            elif h == 4:
                o = basis + struct.unpack_from('<H', data, pos)[0]; pos += 2
            elif h == 5:
                o = basis - struct.unpack_from('<H', data, pos)[0]; pos += 2
            elif h == 6:
                o = struct.unpack_from('<H', data, pos)[0]; pos += 2
            else:
                o = struct.unpack_from('<I', data, pos)[0]; pos += 4
            if hi & 8:
                o *= ptr_size
            prev_id, prev_off = i, o
            out[i] = o
        return out
    # format 5 (seen for 1.7.x): fixed header, then one uint32 offset per id (index = id)
    header = 96  # format, version x4, name[64], pointer size, 0, count; table[id] follows (table[0] = 0)
    n = (len(data) - header) // 4
    table = struct.unpack_from('<%dI' % n, data, header)
    return {i: o for i, o in enumerate(table) if o}


class Lib:
    def __init__(self, path):
        self.map = load(path)
        self.sorted = sorted(set(self.map.values()))

    def off(self, i):
        return self.map.get(i)

    def gap(self, i):
        """Distance from this id's offset to the next larger known offset (an upper bound of the function's extent)."""
        o = self.map.get(i)
        if o is None:
            return None
        k = bisect.bisect_right(self.sorted, o)
        return self.sorted[k] - o if k < len(self.sorted) else None


def image(name):
    with open(SCRATCH + '\\' + name, 'rb') as f:
        return f.read()


def hexs(b):
    return ' '.join('%02X' % x for x in b)
