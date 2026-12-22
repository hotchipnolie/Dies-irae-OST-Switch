# Dies irae OST Switch 1.0

Switch between the visual novel's music and the anime's music while you play.

- **Story:** Config > Sound Setting > BGM version
- **OST player:** Extra > Music Appreciation, buttons at the top. Separate from the story setting.
- 12 anime-only songs added to the OST player
- The music is already included in `ost_switch.dat`, so it works as soon as you install
- Chinese buttons in the Chinese version
- Fixes a bug in the game where a song from Extras kept playing over the menu music

## Works with

| Game | Program |
|---|---|
| Amantes amentes, Steam (English, Chinese) | malie.exe |
| Amantes amentes, DX package | malie.exe |
| Amantes amentes, 4:3 patch | malie_dsp.exe |
| Acta est Fabula, DX package | malie_fabula.exe |

Acta est Fabula was only tested with the Amantes amentes data files.

## Install

1. Close the game.
2. Copy `dinput8.dll` and `ost_switch.dat` into the game folder, next to the .exe you play.
   In Steam: right-click the game > Manage > Browse local files.
   That's it — the switch is ready to use.

### Adding your own music (optional)

The included `ost_switch.dat` already has the music, so you only need this if you want to add
your own songs. It needs [Python](https://www.python.org/) 3.8 or newer, [ffmpeg](https://ffmpeg.org/)
and numpy (`python -m pip install numpy`).

Open a terminal in this folder (the one with this README) and run, with your own two folders:

    python tools/convert_ost.py "C:\Music\Dies irae Anime OST" "D:\Games\Dies irae ~Amantes amentes~"

This converts your songs and puts them inside the `ost_switch.dat` in the game folder. Your music files
are not changed.

- Add `--check` at the end to only see which songs it recognises. That changes nothing.
- It recognises songs by title (file name or tag) and length. [TRACKMAP.md](TRACKMAP.md) lists every title,
  so you can rename a file it misses and run it again. Songs added earlier are kept.
- If you stop it or something goes wrong, the old `ost_switch.dat` stays as it was.
- Copying the `ost_switch.dat` from this download again removes your songs. Run the tool again to put them back.

## Is it safe?

Everything the mod does is in `source/ost_switch.c`. It has no network code. While the game runs it
changes how the game picks music files, and it writes two files in the game folder:
`ost_switch.ini` (your choice) and `ost_switch_log.txt`. It does not change the game's own files or
touch Steam's copy protection. If it doesn't recognise the game, it doesn't add the switch.
Full list: [docs/WHAT_IT_DOES.md](docs/WHAT_IT_DOES.md).

Antivirus programs may still flag it, because it is unsigned and patches a running game.
`source/build.sh` builds the same DLL, see [docs/BUILDING.md](docs/BUILDING.md). SHA-256 of the included one:

    da254ff248b8190d8831a2a6ae5c907f28d767bbcee1bd288a5633b4d2a842e4

The hash can differ if you use another compiler version.

## Problems

Open an issue and attach `ost_switch_log.txt` from the game folder.

## Uninstall

Delete `dinput8.dll`, `ost_switch.dat`, `ost_switch.ini` and `ost_switch_log.txt` from the game folder.

## What's in this repository

| | |
|---|---|
| `dinput8.dll` | The mod |
| `ost_switch.dat` | The music, with the OST already included |
| `assets/` | The same menu files, unpacked, for editing |
| `source/` | Source code of the DLL |
| `tools/convert_ost.py` | Adds your music to `ost_switch.dat` |
| `tools/make_pack.py` | Rebuilds `ost_switch.dat` from `assets/` |
| `tools/malie_pack.py` | Pack code both tools use |
