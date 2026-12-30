#!/bin/sh
# Compilation avec MinGW-w64 (g++ 13 ou plus récent)
set -e
P=x86_64-w64-mingw32
CC=${CC:-$P-gcc-posix}; CXX=${CXX:-$P-g++-posix}
O=$(mktemp -d)
for f in buffer hook trampoline hde/hde64; do $CC -O2 -c minhook/src/$f.c -o $O/$(basename $f).o; done
$P-windres app.rc -O coff -o $O/app.res
F="-std=c++20 -O2 -s -static -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -Wall -Wno-unused-function -Wno-unused-variable -Wno-cast-function-type"
$CXX $F -shared moteur.cpp $O/buffer.o $O/hook.o $O/trampoline.o $O/hde64.o -o VerreLiquide.dll -lgdi32 -ldwmapi -lshcore -ladvapi32
$CXX $F -municode -mwindows appli.cpp $O/app.res -o "Verre liquide.exe" -lgdi32 -ldwmapi -lshcore -ladvapi32 -lcomdlg32 -lshell32
