#!/bin/sh
# Tests the on-screen keyboard's and the keymaps' logic (host/linux/osk.h, keymap.h) on the host's C++ compiler. libretro's key
# numbers are in vendor/libretro. Says nothing about the picture or about a unit.
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CXX=${CXX:-c++}; INC="$REPO/vendor/libretro"
W=$(mktemp -d "${TMPDIR:-/tmp}/pad.XXXXXX") || exit 1; trap 'rm -rf "$W"' EXIT
for t in test_osk test_keymap test_toast; do
  "$CXX" -std=c++17 -O1 -Wall -Wextra -Werror -I"$REPO/host/linux" -I"$INC" -o "$W/$t" "$HERE/pad/$t.cpp" || { echo "FAIL compile ($t)"; exit 1; }
  "$W/$t" || exit 1
done
