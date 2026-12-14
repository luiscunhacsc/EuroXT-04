#!/bin/sh
set -eu
core="cpu.c fpu.c board.c pit.c hd.c session.c timing.c video.c crt.c"
for name in test probe; do
 gcc -O3 -std=c11 -Wall -Wextra $core $name.c -lm -o /tmp/euro-$name
 /tmp/euro-$name
done
if [ "${1:-}" = windows ];then
 winbuild(){ zig cc -target x86_64-windows-gnu -O2 -s -Wall $core "$@"; }
 winbuild windows.c win_audio.c -o EuroXT.exe -lgdi32 -luser32 -lgdiplus -lwinmm -lcomdlg32 -Wl,--subsystem,windows
 winbuild test.c -o Testes.exe
 winbuild probe.c -o BIOS.exe
fi
