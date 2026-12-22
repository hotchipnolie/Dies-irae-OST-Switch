#!/usr/bin/env python3
"""Convert your own copy of the Dies irae anime soundtrack and put it in the mod's ost_switch.dat.

    python convert_ost.py "C:\\Music\\Dies irae Anime OST" "D:\\...\\Dies irae ~Amantes amentes~"

Needs Python 3.8+, numpy and ffmpeg (on PATH, or ffmpeg.exe and ffprobe.exe next to this script).
It reads your music and changes one file, ost_switch.dat in the game folder. Your music files are
not changed. Nothing is downloaded or uploaded.
"""
import argparse, re, shutil, subprocess, sys, tempfile, unicodedata
from pathlib import Path

sys.dont_write_bytecode = True
from malie_pack import PackError, read_pack, replace_pack

HERE = Path(__file__).resolve().parent
AUDIO = {'.flac', '.mp3', '.wav', '.m4a', '.aac', '.ogg', '.opus', '.ape', '.wv', '.alac', '.aiff', '.wma'}


def key(text):
    """Spelling-proof form of a title: no case, accents, spaces or punctuation."""
    t = unicodedata.normalize('NFKD', unicodedata.normalize('NFKC', text)).casefold().replace('ß', 'ss')
    return ''.join(c for c in t if c.isalnum() and not unicodedata.combining(c))


def track_map(path):
    rows = []
    for line in path.read_text(encoding='utf-8').splitlines():
        m = re.match(r'\|\s*(\d{3})\.ogg\s*\|', line)
        if m:
            c = [x.strip() for x in line.strip().strip('|').split('|')]
            names = [c[2]] + [x for x in c[3].split(';') if x.strip()]
            rows.append({'n': int(m[1]), 'title': c[2], 'keys': {key(x) for x in names}, 'lufs': float(c[5]), 'len': float(c[6])})
    if len({r['n'] for r in rows}) != len(rows) or not rows:
        sys.exit('TRACKMAP.md is damaged: no tracks, or a number used twice.')
    return rows


def tool(name):
    for p in (HERE / (name + '.exe'), HERE / name):
        if p.is_file():
            return str(p)
    p = shutil.which(name)
    if not p:
        sys.exit(name + ' was not found. Install ffmpeg, or put ffmpeg.exe and ffprobe.exe next to this script.')
    return p


def run(cmd):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding='utf-8', errors='replace')


def load_pack(path):
    """The mod's pack as {name: bytes}, or stop with a message."""
    if not path.is_file():
        sys.exit('No ost_switch.dat in %s. Copy dinput8.dll and ost_switch.dat there first.' % path.parent)
    files = read_pack(path)
    if 'data/screen/config/ost_sound.svg' not in files:
        sys.exit("%s doesn't contain the mod's menu files. Copy the one from the download again." % path)
    return files


def main():
    ap = argparse.ArgumentParser(description='Convert your own anime OST for the OST switch mod.')
    ap.add_argument('ost', type=Path, help='folder with your anime soundtrack (subfolders are searched)')
    ap.add_argument('game', type=Path, help='game folder, the one with data1.dat')
    ap.add_argument('--check', action='store_true', help='only show which songs were found')
    a = ap.parse_args()
    if not a.ost.is_dir():
        sys.exit('Soundtrack folder not found: %s' % a.ost)
    if not (a.game / 'data1.dat').is_file():
        sys.exit('No data1.dat in %s. Point this at the game folder.' % a.game)
    pack = a.game / 'ost_switch.dat'
    packed = {n for n in load_pack(pack) if n.startswith('data/bgm/')}
    if not a.check:
        try:
            open(pack, 'r+b').close()       # find out now, not after converting everything
        except OSError as e:
            sys.exit("Can't change ost_switch.dat: %s\nClose the game and try again." % e)
    ffmpeg, ffprobe = tool('ffmpeg'), tool('ffprobe')
    tracks = track_map(next(p for p in (HERE.parent / 'TRACKMAP.md', HERE / 'TRACKMAP.md') if p.is_file()))

    songs = []
    for f in sorted(p for p in a.ost.rglob('*') if p.suffix.lower() in AUDIO):
        r = run([ffprobe, '-v', 'error', '-show_entries', 'format=duration:format_tags=title', '-of', 'default=nw=1', str(f)]).stdout
        d = re.search(r'duration=([\d.]+)', r)
        t = re.search(r'TAG:title=(.+)', r, re.I)
        names = {key(f.stem), key(re.sub(r'^[\s\d.\-_]+', '', f.stem))}
        if t:
            names.add(key(t[1]))
        if d:
            songs.append((f, names, float(d[1])))

    found, missing = [], []
    for t in tracks:
        hits = [s for s in songs if s[1] & t['keys']]
        good = [s for s in hits if abs(s[2] - t['len']) <= 12]
        if good:
            found.append((t, min(good, key=lambda s: abs(s[2] - t['len']))[0]))
        else:
            missing.append((t, 'wrong length, probably another version' if hits else 'not found'))
    print('%d of %d songs found.' % (len(found), len(tracks)))
    for t, why in missing:
        kept = ' (already in ost_switch.dat, kept)' if 'data/bgm/%d.ogg' % t['n'] in packed else ''
        print('  %d  %s: %s%s' % (t['n'], t['title'], why, kept))
    if a.check or not found:
        return 0 if found else 1

    out = Path(tempfile.mkdtemp(prefix='ost_switch_'))
    try:
        return convert(ffmpeg, found, out, pack)
    finally:
        shutil.rmtree(out, ignore_errors=True)


def convert(ffmpeg, found, out, pack):
    """Convert the songs into the folder out, then put them in the pack."""
    new = {}
    bad = 0
    for i, (t, f) in enumerate(found, 1):
        e = run([ffmpeg, '-hide_banner', '-nostdin', '-i', str(f), '-map', '0:a:0', '-af', 'ebur128=peak=true:framelog=quiet', '-f', 'null', '-']).stderr
        s = e.split('Summary:')[-1]
        loud, peak = re.search(r'I:\s+(-?[\d.]+)', s), re.search(r'Peak:\s+(-?[\d.]+)', s)
        ok = False
        if loud and peak:
            top = 6 if t['n'] >= 200 or t['n'] in (101, 161, 162, 167) else 12
            gain = max(-12, min(top, t['lufs'] - float(loud[1])))
            quiet = 'silenceremove=start_periods=1:start_threshold=-65dB'
            af = '%s,areverse,%s,areverse,volume=%.2fdB,aresample=44100' % (quiet, quiet, gain)
            if float(peak[1]) + gain > -0.3:
                af += ',alimiter=limit=0.97:level=false:attack=3:release=60'
            tmp = out / ('%d.ogg' % t['n'])
            r = run([ffmpeg, '-v', 'error', '-nostdin', '-y', '-i', str(f), '-map', '0:a:0', '-af', af, '-map_metadata', '-1',
                     '-ac', '2', '-ar', '44100', '-c:a', 'libvorbis', '-q:a', '5', str(tmp)])
            ok = r.returncode == 0 and tmp.is_file() and tmp.stat().st_size > 10000
            if ok:
                new['data/bgm/%d.ogg' % t['n']] = tmp.read_bytes()
        bad += not ok
        print('[%d/%d] %d.ogg  %s%s' % (i, len(found), t['n'], t['title'], '' if ok else '  FAILED'), flush=True)
    if not new:
        print('No song could be converted. ost_switch.dat was not changed.')
        return 1
    print('Writing and checking ost_switch.dat ...', flush=True)
    files = load_pack(pack)
    files.update(new)
    replace_pack(pack, files)
    total = sum(n.startswith('data/bgm/') for n in files)
    print('Done. Songs added or replaced: %d. Songs now in %s: %d' % (len(new), pack, total))
    if bad:
        print('Songs that failed: %d. If ost_switch.dat already had them, the old ones were kept.' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(errors='replace')        # some consoles can't show every title
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit('Stopped. ost_switch.dat is intact.')
    except PackError as e:
        sys.exit('Error: %s\nost_switch.dat was not changed.' % e)
    except OSError as e:
        sys.exit('Error: %s\nost_switch.dat was not changed. If the game is running, close it and try again.' % e)
