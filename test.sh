#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d "${TMPDIR:-/tmp}/pulse-lab.XXXXXXXX")
export TMPDIR="$work"
echo "Test directory: $work"
flags="-Wall -Wextra -Werror -Icore -O2"
clang $flags -std=c11 -ffreestanding -c core/pulse.c -o "$work/core.o"
clang $flags -std=c11 tests/limits.c "$work/core.o" -o "$work/limits"
clang++ $flags -std=c++17 host/offline.cpp "$work/core.o" -o "$work/offline"
"$work/limits"
"$work/offline"
clang $flags -std=c11 -ffreestanding -c core/panel.c -o "$work/panel.o"
clang $flags -std=c11 tests/panel.c "$work/core.o" "$work/panel.o" -o "$work/panel"
"$work/panel"
clang $flags -fobjc-arc tests/view.m "$work/panel.o" -framework Cocoa -o "$work/view"
"$work/view" "$work/view.png"
echo "PASS AppKit offscreen render"
rm "$work/view" "$work/view.png"
rm "$work/panel" "$work/panel.o"
# All foreground processes exited. Only named, reproducible outputs are disposable.
rm "$work/core.o" "$work/limits" "$work/offline"
rm -f "$work/xcrun_db"
rmdir "$work"
