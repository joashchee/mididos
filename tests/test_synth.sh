#!/bin/sh
# Tests the built-in synthesizer on this computer: Neumetik MIDI's C calls (host/synth, cargo test) and the thread and ring that
# feed the sound path (host/linux/synth.c). Needs Rust. Says nothing about a unit's speed.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd); REPO="$HERE/.."
CC=${CC:-cc}
T="$REPO/build/synth-host"; rc=0; mkdir -p "$T"
CARGO_TARGET_DIR="$T" cargo test --release --offline --locked --quiet --manifest-path "$REPO/host/synth/Cargo.toml" > "$T/cargo.txt" 2>&1 || rc=1
if [ $rc = 0 ]; then grep 'test result' "$T/cargo.txt"; else cat "$T/cargo.txt"; echo "FAIL the synthesizer's own tests"; fi
CARGO_TARGET_DIR="$T" cargo build --release --offline --locked --quiet --manifest-path "$REPO/host/synth/Cargo.toml"
"$CC" -std=gnu11 -O1 -Wall -Wextra -Werror -pthread -DMIDIDOS_SYNTH -I"$REPO/host/linux" -o "$T/test_synth" \
  "$HERE/synth/test_synth.c" "$REPO/host/linux/synth.c" "$T/release/libmididos_synth.a" -lm
# The limiter after the synthesizer (host/linux/limiter.h), alone.
"$CC" -std=gnu11 -O2 -Wall -Wextra -Werror -I"$REPO/host/linux" -o "$T/test_limiter" "$HERE/synth/test_limiter.c" -lm
"$T/test_limiter" || rc=1
# What a General MIDI sequencer expects of a synthesizer (tests/synth/test_gm.c), on the built-in instruments, and below on Fluid (R3) GM: a FAIL is a finding.
"$CC" -std=gnu11 -O1 -Wall -Wextra -Werror -o "$T/test_gm" "$HERE/synth/test_gm.c" "$T/release/libmididos_synth.a" -lm -lpthread -ldl
"$T/test_gm" > "$T/gm.txt" || { grep '^FAIL' "$T/gm.txt"; rc=1; }
grep -c '^ok' "$T/gm.txt" | sed 's/^/GM conformance: ok /'
again() { "$T/test_synth" "$@" > "$T/out" || rc=1; grep -v '^ok   \(built\|starts\|a note sent\|silent\|and is added\|quiet\|the figures\)' "$T/out" || true; }
"$T/test_synth" || rc=1
again /nowhere/FluidR3_GM.sf2 -1
BANK="$REPO/build/soundfont/FluidR3_GM.sf2"
if [ -f "$BANK" ]; then
  again "$BANK" 1
  "$T/test_gm" "$BANK" > "$T/gm-bank.txt" || { grep '^FAIL' "$T/gm-bank.txt"; rc=1; }
  grep -c '^ok' "$T/gm-bank.txt" | sed 's/^/GM conformance with the sound bank: ok /'
else echo "skip the sound bank: run scripts/fetch-soundfont.sh first"; fi

# The level and load test: STRIVING.MID (the test corpus; it plays hot) must peak just under full scale at the levels in
# host/linux/synth.c, through Fluid (R3) GM and through Neumetik's own instruments. Skipped without the file (it is not
# distributed here: its hash is below).
SONG="${MIDIDOS_CORPUS:-/nowhere}/mid/STRIVING.MID"     # MIDIDOS_CORPUS: the folder with mid/STRIVING.MID
SONG_SHA=38fbe6c498e00504b3182dfb9a7d77476093ded0ac418bd2afbb2e089be05fcd
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
if [ -f "$SONG" ] && [ "$(sha "$SONG")" = "$SONG_SHA" ]; then
  CARGO_TARGET_DIR="$T" cargo build --release --offline --locked --quiet --manifest-path "$REPO/host/synth/Cargo.toml" --example level
  level() { # bank, the gain's name in synth.c
    gain=$(sed -n "s/^#define $2 \([0-9.]*\)f.*/\1/p" "$REPO/host/linux/synth.c")
    "$T/release/examples/level" "$SONG" "$1" > "$T/level.txt" || { echo "FAIL the level test ran ($1)"; rc=1; return; }
    sed 's/^/     /' "$T/level.txt"
    peak=$(sed -n 's/^peak \([0-9.]*\) .*/\1/p' "$T/level.txt")
    if awk -v p="$peak" -v g="$gain" 'BEGIN { x = p * g; exit !(x >= 0.95 && x <= 0.99) }'; then
      echo "ok   STRIVING.MID peaks at $(awk -v p="$peak" -v g="$gain" 'BEGIN { printf "%.3f", p * g }') of full scale with $2 $gain"
    else echo "FAIL STRIVING.MID peaks at $(awk -v p="$peak" -v g="$gain" 'BEGIN { printf "%.3f", p * g }') with $2 $gain: set it to $(sed -n 's/^gain for a peak of 0.980: //p' "$T/level.txt")"; rc=1; fi
  }
  if [ -f "$BANK" ]; then level "$BANK" GAIN_BANK; else echo "skip the bank's level: run scripts/fetch-soundfont.sh first"; fi
  level none GAIN_OWN
else
  echo "skip the level test: set MIDIDOS_CORPUS to a folder with mid/STRIVING.MID (SHA-256 $SONG_SHA)"
fi
exit $rc
