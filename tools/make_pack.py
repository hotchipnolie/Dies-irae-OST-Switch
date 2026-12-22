#!/usr/bin/env python3
"""Build the music-free ost_switch.dat of this repository from the assets folder.

    python tools/make_pack.py            build it
    python tools/make_pack.py --check    only check that the existing one matches assets

Players don't need this. Needs Python 3.8+ and numpy.
"""
import argparse
import sys
from pathlib import Path

sys.dont_write_bytecode = True
from malie_pack import PackError, read_pack, replace_pack

ROOT = Path(__file__).resolve().parent.parent
ASSETS, PACK = ROOT / 'assets', ROOT / 'ost_switch.dat'
FOLDERS = ('extra', 'screen', 'screen.cn')      # no bgm: this pack never contains music


def main():
    ap = argparse.ArgumentParser(description='Build the music-free ost_switch.dat from the assets folder.')
    ap.add_argument('--check', action='store_true', help='compare only, write nothing')
    a = ap.parse_args()
    files = {}
    for folder in FOLDERS:
        for f in (ASSETS / folder).rglob('*'):
            if f.is_file():
                if f.suffix.lower() not in ('.csv', '.dzi', '.png', '.svg'):
                    sys.exit('Unexpected file, not packed: %s' % f)
                files['data/' + f.relative_to(ASSETS).as_posix()] = f.read_bytes()
    if not files:
        sys.exit('Nothing to pack in %s' % ASSETS)
    try:
        if a.check:
            packed = read_pack(PACK)
            wrong = sorted(n for n in files.keys() | packed.keys() if files.get(n) != packed.get(n))
            if wrong:
                sys.exit('ost_switch.dat does not match assets:\n  ' + '\n  '.join(wrong))
            print('ost_switch.dat matches assets: %d files, no music.' % len(files))
        else:
            replace_pack(PACK, files)
            print('Packed %d files into %s' % (len(files), PACK))
    except (OSError, PackError) as e:
        sys.exit('Error: %s' % e)


if __name__ == '__main__':
    main()
