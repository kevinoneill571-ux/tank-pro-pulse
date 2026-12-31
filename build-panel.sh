#!/bin/sh
set -eu
cd "$(dirname "$0")"
work=$(mktemp -d "${TMPDIR:-/tmp}/pulse-panel.XXXXXXXX")
export TMPDIR="$work"
echo "Building in $work"
app="Pulse Lab.app/Contents"
mkdir -p "$app/MacOS"
clang -Wall -Werror -Icore -O2 -fobjc-arc host/Panel.m core/panel.c core/click.c -framework Cocoa -o "$work/PulseLab"
cp host/Info.plist "$app/Info.plist"
cp "$work/PulseLab" "$app/MacOS/PulseLab"
rm -f "$work/PulseLab" "$work/xcrun_db"
rmdir "$work"
