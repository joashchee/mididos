#!/bin/sh
# Applies mididos's changes to an unpacked DOSBox Pure source tree (see NOTICE). Every build runs it; running it again does nothing.
#   core/prepare.sh SOURCE_DIR
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${1:?usage: prepare.sh SOURCE_DIR}
[ -f "$SRC/keyb2joypad.h" ] || { echo "prepare: $SRC is not a DOSBox Pure source tree" >&2; exit 1; }
# the Keyb2Joypad data has no licence that passes on: empty tables instead, and its source form and converter removed
cmp -s "$HERE/keyb2joypad-empty.cpp" "$SRC/keyb2joypad.cpp" || cp "$HERE/keyb2joypad-empty.cpp" "$SRC/keyb2joypad.cpp"
rm -f "$SRC/keyb2joypad.yml" "$SRC/keyb2joypad-yml-to-c.js"
