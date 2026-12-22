# Building dinput8.dll

Needs three files from `source/`: `ost_switch.c`, `dinput8.def` and `build.sh`. There are no other
libraries or headers beyond what comes with MinGW-w64.

## Tools used for the released DLL

| | Version |
|---|---|
| System | Ubuntu 24.04 |
| Compiler | i686-w64-mingw32-gcc (GCC) 13-win32, package gcc-mingw-w64-i686 13.2.0-6ubuntu1+26.1 |
| Linker | GNU ld 2.41.90.20240122, package binutils-mingw-w64-i686 2.41.90.20240122-1ubuntu1+11.4 |
| Headers | mingw-w64-i686-dev 11.0.1-3build1 |

## Commands

    sudo apt install gcc-mingw-w64-i686
    cd source
    sh build.sh

`build.sh` runs:

    i686-w64-mingw32-gcc -O2 -Wall -c -o ost_switch.o ost_switch.c
    i686-w64-mingw32-gcc -shared -static-libgcc -s -Wl,--no-insert-timestamp -o dinput8.dll ost_switch.o dinput8.def -lkernel32

The DLL must be 32-bit, because the game is. `dinput8.def` exports `DirectInput8Create` under the plain
name the game looks for:

    LIBRARY dinput8.dll
    EXPORTS
     DirectInput8Create=DirectInput8Create@20 @1

No build time is stored, so the same versions give exactly the same file. SHA-256 of the released DLL:

    da254ff248b8190d8831a2a6ae5c907f28d767bbcee1bd288a5633b4d2a842e4

Other compiler versions give a working DLL with a different hash.
