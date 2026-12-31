#!/bin/sh
set -eu
root=$(CDPATH= cd "$(dirname "$0")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/pulse-bench.XXXXXXXX")
export TMPDIR="$work"
trap 'rm -f "$work/bench.dylib" "$work/xcrun_db"; rmdir "$work"' EXIT
clang -Wall -Wextra -Werror -O2 -dynamiclib -I"$root/core" "$root/core/pulse.c" "$root/core/panel.c" "$root/core/click.c" "$root/host/bench.c" "$root/core/follow.c" "$root/host/virtual.c" -o "$work/bench.dylib"
python3 -B "$root/host/bench.py" "$work/bench.dylib" "$@"
