# What the DLL does

The game uses a Windows file called `dinput8.dll` for keyboard, mouse and controller input. Windows looks
in the game folder first, so it loads the mod instead. The mod loads the real `dinput8.dll` from the Windows
system folder and passes the game's one request (`DirectInput8Create`) on to it.

It then looks through the running game's code for the music, settings, Extras and file-reading functions.
If the main ones aren't all found, it doesn't add the switch.

**It changes the game in memory only.** The game's files on disk are not modified, and the changes are gone
when the game closes.

## Memory it changes

| Place in the game | Bytes replaced | Why |
|---|---|---|
| Function that builds a music file's path | 7 | Choose the VN or anime file |
| Function that sets loop points | 8 | Skip VN loop points for anime songs |
| Function that sets one yes/no option | 7 | Receive the click on VN/Anime and restart the song |
| General "open a file" function | 9 | Use the mod's screens and `ost_switch.dat` |
| Function that sets up the Extras music screen | 9 | Add the two Extras buttons |
| Function that starts menu and story music | 8 | Stop an Extras song that would keep playing |

Each one gets a jump to the mod's code, which normally goes on to call the original function. The last two
are left alone if the mod doesn't recognise that part of the game.

It also:

- replaces one entry in the game's import table, for the Windows clock function `GetSystemTimeAsFileTime`.
  The clock still works normally. The mod uses the call to notice when the game's code is ready.
- sets the value of an existing hidden option (`SystemVoice`), which the VN/Anime buttons reuse. The game
  may save that value with its own settings.
- reserves 4 KB of executable memory for the replaced instructions.

**Steam:** the Steam version's code is encrypted on disk and Steam unpacks it when the game starts. The mod
waits until that has happened. It doesn't remove, bypass or change Steam's copy protection.

## Files

Everything is in the game folder unless noted.

| File | Use |
|---|---|
| `ost_switch.ini` | Read and written. The two VN/Anime choices |
| `ost_switch_log.txt` | Deleted and written again at each start. Memory addresses and error messages, no personal information |
| `ost_switch.dat` | Read. The mod's menu files and your songs |
| `data\...` | Only for files that `ost_switch.dat` doesn't have. Read through the game's own file code. This version doesn't use it |
| `dinput8.dll` in the Windows system folder | Loaded |

It doesn't write to the registry or start other programs.

## Network

None. The DLL only links to `KERNEL32.dll` and `msvcrt.dll`, and has no code for sending or receiving data.
This is about the DLL only: the game and Steam may go online by themselves.

## Antivirus warnings

It is unsigned, takes the name of a Windows file and changes a running program's memory. Some malware does
the same, so a warning is possible. You can read `source/ost_switch.c` and build the DLL yourself, see
[BUILDING.md](BUILDING.md).
