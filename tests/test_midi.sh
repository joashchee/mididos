#!/bin/sh
# Tests the MIDI queue (host/linux/midi.c) on this computer's C compiler, without ALSA. Says nothing about a device.
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CC=${CC:-cc}
W=$(mktemp -d "${TMPDIR:-/tmp}/midi.XXXXXX") || exit 1; trap 'rm -rf "$W"' EXIT
"$CC" -std=gnu11 -O1 -Wall -Wextra -Werror -pthread -I"$REPO/host/linux" -o "$W/test_midi" "$HERE/midi/test_midi.c" "$REPO/host/linux/midi.c" || { echo "FAIL compile"; exit 1; }
"$W/test_midi" || exit 1
"${CXX:-c++}" -std=c++11 -O1 -Wall -Wextra -Werror -I"$REPO/core" -o "$W/test_mpu" "$HERE/midi/test_mpu_record.cpp" || { echo "FAIL compile (recording)"; exit 1; }
"$W/test_mpu"
