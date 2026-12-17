#!/bin/sh
# Tests the on-screen keyboard's and the keymaps' logic (host/linux/osk.h, keymap.h) on the host's C++ compiler. Needs the core's
# source (scripts/fetch-core.sh) for libretro's key numbers. Says nothing about the picture or about a unit.
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CXX=${CXX:-c++}; INC="$REPO/build/dosbox-pure/libretro-common/include"
[ -f "$INC/libretro.h" ] || { echo "fetch the core first: scripts/fetch-core.sh" >&2; exit 1; }
W=$(mktemp -d "${TMPDIR:-/tmp}/pad.XXXXXX") || exit 1; trap 'rm -rf "$W"' EXIT
for t in test_osk test_keymap test_toast; do
  "$CXX" -std=c++17 -O1 -Wall -Wextra -Werror -I"$REPO/host/linux" -I"$INC" -o "$W/$t" "$HERE/pad/$t.cpp" || { echo "FAIL compile ($t)"; exit 1; }
  "$W/$t" || exit 1
done
