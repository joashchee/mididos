#!/bin/sh
# Fetches the built-in synthesizer's bank at the pinned hash (soundfont/PIN) into build/soundfont: FluidR3_GM.sf2 with its
# COPYING and README. Prints the folder.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd); . "$REPO/soundfont/PIN"
B="$REPO/build"; TAR="$B/$(basename "$SF_URL")"; OUT="$B/soundfont"
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
mkdir -p "$B"
if [ -f "$OUT/$SF2_NAME" ] && [ "$(sha "$OUT/$SF2_NAME")" = "$SF2_SHA256" ]; then echo "$OUT"; exit 0; fi
if [ ! -f "$TAR" ]; then curl -sSfL -o "$TAR.part" "$SF_URL"; mv "$TAR.part" "$TAR"; fi
[ "$(sha "$TAR")" = "$SF_SHA256" ] || { echo "fetch-soundfont: wrong hash for $TAR" >&2; exit 1; }
rm -rf "$OUT" "$B/$SF_DIR"
tar xzf "$TAR" -C "$B" "$SF_DIR/$SF2_NAME" "$SF_DIR/COPYING" "$SF_DIR/README"
mv "$B/$SF_DIR" "$OUT"
chmod 644 "$OUT"/*
[ "$(sha "$OUT/$SF2_NAME")" = "$SF2_SHA256" ] || { echo "fetch-soundfont: $SF2_NAME is not the one pinned" >&2; exit 1; }
echo "$OUT"
