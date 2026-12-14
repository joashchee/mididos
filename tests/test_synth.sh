#!/bin/sh
# Tests the built-in synthesizer on this computer: Neumetik MIDI's C calls (host/synth, cargo test) and the thread and ring that
# feed the sound path (host/linux/synth.c). Needs Rust. Says nothing about a unit's speed.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CC=${CC:-cc}
T="$REPO/build/synth-host"
CARGO_TARGET_DIR="$T" cargo test --release --offline --locked --quiet --manifest-path "$REPO/host/synth/Cargo.toml" 2>&1 | grep -E 'test result|FAIL|panicked' || true
CARGO_TARGET_DIR="$T" cargo build --release --offline --locked --quiet --manifest-path "$REPO/host/synth/Cargo.toml"
"$CC" -std=gnu11 -O1 -Wall -Wextra -Werror -pthread -DMIDIDOS_SYNTH -I"$REPO/host/linux" -o "$T/test_synth" \
  "$HERE/synth/test_synth.c" "$REPO/host/linux/synth.c" "$T/release/libmididos_synth.a" -lm
"$T/test_synth"
