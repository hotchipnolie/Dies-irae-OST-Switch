#!/bin/sh
# Builds dinput8.dll. Needs the MinGW-w64 32-bit compiler (package gcc-mingw-w64-i686).
set -e
i686-w64-mingw32-gcc -O2 -Wall -c -o ost_switch.o ost_switch.c
i686-w64-mingw32-gcc -shared -static-libgcc -s -Wl,--no-insert-timestamp -o dinput8.dll ost_switch.o dinput8.def -lkernel32
rm -f ost_switch.o
