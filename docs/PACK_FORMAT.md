# ost_switch.dat

`ost_switch.dat` is an ordinary Malie engine pack, the same format as the game's own `data1.dat`.
It holds everything the mod needs:

| In the pack | Contents |
|---|---|
| `data/extra`, `data/screen`, `data/screen.cn` | Menu files, from `assets/` |
| `data/bgm` | Your songs, added by `tools/convert_ost.py`. Not in the download |

## Tools

All three need Python 3.8+ and numpy.

- `tools/make_pack.py` rebuilds the download's `ost_switch.dat` from `assets/`. The same files always give
  the same pack. Add `--check` to only compare. It never packs music.
- `tools/convert_ost.py` also needs ffmpeg. It converts your songs in a temporary folder and writes a new
  pack, `ost_switch.dat.new`, from the old pack's files plus the new songs. It reads that back, compares
  every file, and only then replaces the old pack.
- `tools/malie_pack.py` reads and writes packs for the other two.

If the computer switches off or the program is killed, `ost_switch.dat.new` can be left behind. You can delete it.
A pack with music in it is only for you, so don't share it.

## Layout

All numbers are 32-bit little-endian. This is the layout after decryption.

| Part | Contents |
|---|---|
| Header, 16 bytes | `LIBP`, number of entries, number of files, 0 |
| Entries, 32 bytes each | name (20 bytes, cp932, zero-padded), flags, A, B |
| Offset table, 4 bytes per file | start of each file, in units of 1024 bytes |
| Padding | zeros up to a multiple of 1024 |
| Files | each one padded with zeros to a multiple of 1024 |

- **Folder:** flags 0. A = number of its first child entry, B = how many children. Children are stored next to each other.
- **File:** flags 0x10000. A = its number in the offset table, B = its size in bytes.
- Entry 0 is the unnamed root. Its only child is `data`.
- File offsets count from the end of the padded header.
- Names can be 19 bytes at most.

## Encryption

The whole file is encrypted in 16-byte blocks, with the same key as the game's `data1.dat` to `data3.dat`.
Each block depends only on its position, so the game can read from the middle of a file. To encrypt a block:

1. Split it into four 32-bit words.
2. Rotate each word by an amount taken from a 32-byte key and the block number, then XOR it with a
   constant rotated the same way.
3. XOR bytes 1 to 15 with byte 0.

`encrypt()` and `decrypt()` in `tools/malie_pack.py` have the exact steps and the key.
