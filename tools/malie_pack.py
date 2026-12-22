"""Read and write Malie packs such as ost_switch.dat. Used by convert_ost.py and make_pack.py.

The format is described in docs/PACK_FORMAT.md. Files are handled as {'data/...': bytes}.
"""
import os
import struct
import sys
from pathlib import Path

if sys.version_info < (3, 8):
    sys.exit('This needs Python 3.8 or newer.')
try:
    import numpy as np
except ImportError:
    sys.exit('numpy was not found. Install it with:  python -m pip install numpy')

SECTOR = 1024
CHUNK = 1 << 20             # read and write 1 MB at a time
IS_FILE = 0x10000

# Key of the game's own data1-3.dat packs. The game decrypts every pack it opens with it.
KEY = bytes.fromhex('a4a7a6a1a0a3a2acafaea9a8abaab4b7b6b1b0b3b2bcbfbeb9b8bbbaa1a9b1b9')
WORDS = (0x39653542, 0x76706367, 0x69454462, 0x71334334)


class PackError(Exception):
    pass


def rotl(x, n):
    x, n = np.asarray(x, np.uint32), np.asarray(n, np.uint32) & 31
    return np.where(n == 0, x, (x << n) | (x >> ((32 - n) & 31))).astype(np.uint32)


def rotr(x, n):
    return rotl(x, -np.asarray(n, np.int64) & 31)


def _amounts(count, offset):
    """How far to rotate in each block. offset: where the data starts in the pack, a multiple of 16."""
    block = offset // 16 + np.arange(count)
    return lambda n: np.frombuffer(KEY, np.uint8)[(block + n) & 31].astype(np.int64) ^ 0xA5


def encrypt(data, offset=0):
    """data must be a multiple of 16 bytes."""
    a = np.frombuffer(data, np.uint8).reshape(-1, 16).copy()
    w = a.view('<u4')
    amount = _amounts(len(a), offset)
    w[:, 0] = rotl(w[:, 0], amount(12)) ^ rotr(WORDS[0], amount(0))
    w[:, 1] = rotr(w[:, 1], amount(15)) ^ rotl(WORDS[1], amount(3))
    w[:, 2] = rotl(w[:, 2], amount(-14)) ^ rotr(WORDS[2], amount(6))
    w[:, 3] = rotr(w[:, 3], amount(-11)) ^ rotl(WORDS[3], amount(9))
    a[:, 1:] ^= a[:, :1]
    return a.tobytes()


def decrypt(data, offset=0):
    """The same steps as encrypt(), backwards."""
    a = np.frombuffer(data, np.uint8).reshape(-1, 16).copy()
    a[:, 1:] ^= a[:, :1]
    w = a.view('<u4')
    amount = _amounts(len(a), offset)
    w[:, 0] = rotr(w[:, 0] ^ rotr(WORDS[0], amount(0)), amount(12))
    w[:, 1] = rotl(w[:, 1] ^ rotl(WORDS[1], amount(3)), amount(15))
    w[:, 2] = rotr(w[:, 2] ^ rotr(WORDS[2], amount(6)), amount(-14))
    w[:, 3] = rotl(w[:, 3] ^ rotl(WORDS[3], amount(9)), amount(-11))
    return a.tobytes()


def _pad(b):
    return b.ljust((len(b) + SECTOR - 1) // SECTOR * SECTOR, b'\0')


def read_pack(path):
    """Return every file in a pack as {'data/...': bytes}. Raises PackError if the pack is damaged."""
    with open(path, 'rb') as f:
        size = os.fstat(f.fileno()).st_size

        def read(pos, length):
            if pos + length > size:
                raise PackError('%s is damaged or incomplete' % path)
            start, end = pos & ~15, (pos + length + 15) & ~15
            f.seek(start)
            parts = []
            for at in range(start, end, CHUNK):
                raw = f.read(min(CHUNK, end - at))
                parts.append(decrypt(raw.ljust((len(raw) + 15) & ~15, b'\0'), at))
            return b''.join(parts)[pos - start:pos - start + length]

        if size < 16 or read(0, 4) != b'LIBP':
            raise PackError('%s is not a Malie pack' % path)
        count, nfiles = struct.unpack('<II', read(4, 8))
        table = read(16, 32 * count)
        offsets = struct.unpack('<%dI' % nfiles, read(16 + 32 * count, 4 * nfiles))
        base = (16 + 32 * count + 4 * nfiles + SECTOR - 1) // SECTOR * SECTOR
        files, seen = {}, set()

        def walk(folder, first, n):
            for i in range(first, first + n):
                if i >= count or i in seen:
                    raise PackError('%s has a damaged file list' % path)
                seen.add(i)
                name, flags, a, b = struct.unpack_from('<20sIII', table, i * 32)
                name = folder + name.split(b'\0')[0].decode('cp932', 'replace')
                if not flags & IS_FILE:
                    walk(name + '/' if name else '', a, b)
                elif a >= nfiles or name in files:
                    raise PackError('%s has a damaged file list' % path)
                else:
                    files[name] = read(base + offsets[a] * SECTOR, b)

        walk('', 0, 1)
        return files


def write_pack(path, files):
    """Write {'data/...': bytes} as a pack. The same files always give the same pack."""
    tree = {}
    for name, content in files.items():
        parts = name.split('/')
        for p in parts:
            if len(p.encode('cp932')) > 19:
                raise PackError('Name too long for a pack (19 bytes at most): %s' % name)
        node = tree
        for p in parts[:-1]:
            node = node.setdefault(p, {})
        node[parts[-1]] = content

    entries, contents = [[b'', 0, 0, 0]], []      # name, flags, first child or file number, count or size

    def add(node, me):
        first = len(entries)
        entries[me][2:] = [first, len(node)]
        names = sorted(node)
        entries.extend([n.encode('cp932'), 0, 0, 0] for n in names)
        for i, n in enumerate(names):
            if isinstance(node[n], dict):
                add(node[n], first + i)
            else:
                entries[first + i][1:] = [IS_FILE, len(contents), len(node[n])]
                contents.append(node[n])

    add(tree, 0)
    offsets, pos = [], 0
    for c in contents:
        offsets.append(pos)
        pos += (len(c) + SECTOR - 1) // SECTOR
    head = struct.pack('<4sIII', b'LIBP', len(entries), len(contents), 0)
    head += b''.join(struct.pack('<20sIII', *e) for e in entries)
    head += struct.pack('<%dI' % len(offsets), *offsets)

    with open(path, 'wb') as f:
        for part in [head] + contents:
            part = _pad(part)
            for at in range(0, len(part), CHUNK):
                f.write(encrypt(part[at:at + CHUNK], f.tell()))
        f.flush()
        os.fsync(f.fileno())


def replace_pack(path, files):
    """Write a new pack next to the old one, read it back, and only then swap them.

    If anything goes wrong before the swap, the old pack is still there, unchanged.
    """
    path = Path(path)
    new = path.with_name(path.name + '.new')
    try:
        write_pack(new, files)
        if read_pack(new) != files:
            raise PackError('The new pack did not read back correctly')
        os.replace(new, path)
    finally:
        try:
            new.unlink()        # already gone if the swap worked
        except OSError:
            pass
