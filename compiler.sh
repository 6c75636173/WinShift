#!/bin/sh
# Compile WinShift avec MinGW-w64 (g++ 13 ou plus récent). Résultat dans dist/
# Ubuntu / Debian / WSL : sudo apt install g++-mingw-w64-x86-64-posix
set -e
cd "$(dirname "$0")/src"
P=x86_64-w64-mingw32
CC=${CC:-$P-gcc-posix}; CXX=${CXX:-$P-g++-posix}
O=$(mktemp -d); mkdir -p ../dist
for f in buffer hook trampoline hde/hde64; do $CC -O2 -c minhook/src/$f.c -o "$O/$(basename $f).o"; done
$P-windres app.rc -O coff -o "$O/app.res"
F="-std=c++20 -Os -s -static -ffunction-sections -fdata-sections -Wl,--gc-sections -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -Wall -Wno-unused-function -Wno-unused-variable -Wno-cast-function-type"
$CXX $F -shared moteur.cpp "$O/buffer.o" "$O/hook.o" "$O/trampoline.o" "$O/hde64.o" -o ../dist/WinShift.dll -lgdi32 -ldwmapi -lshcore -ladvapi32
$CXX $F -municode -mwindows appli.cpp "$O/app.res" -o ../dist/WinShift.exe -lgdi32 -ldwmapi -lshcore -ladvapi32 -lcomdlg32 -lshell32 -lpsapi -lrstrtmgr -lole32 -loleaut32 -luuid -lshlwapi -lwindowscodecs -lruntimeobject -lpropsys -lpowrprof -lwininet -loleacc -lwbemuuid -ldxva2
# Petit programme de secours, sans bibliothèque C
$CC -Os -s -Wall -Wno-cast-function-type -ffreestanding -fno-stack-protector -nostartfiles -nostdlib -mwindows -Wl,-e,entree secours.c -o ../dist/WinShiftSecours.exe -lkernel32 -luser32 -ladvapi32 -lshell32
rm -rf "$O"
