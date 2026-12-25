#!/bin/sh
# Fetches the synthesizer's bank at the hashes in soundfont/PIN into build/soundfont. MIDIDOS_SOUNDFONT names a copy that is there already.
set -eu
cd "$(dirname "$0")/.."; . soundfont/PIN
O=build/soundfont; T=build/$(basename "$SF_URL"); sha() { shasum -a 256 "$1" | cut -d' ' -f1; }
mkdir -p $O
if [ -f "$O/$SF2_NAME" ] && [ "$(sha "$O/$SF2_NAME")" = "$SF2_SHA256" ]; then exit 0; fi
if [ -n "${MIDIDOS_SOUNDFONT:-}" ]; then cp "$MIDIDOS_SOUNDFONT/$SF2_NAME" "$MIDIDOS_SOUNDFONT/COPYING" $O/
else
	[ -f "$T" ] || { curl -sSfL -o "$T.part" "$SF_URL"; mv "$T.part" "$T"; }
	[ "$(sha "$T")" = "$SF_SHA256" ] || { echo "fetch-soundfont: wrong hash for $T" >&2; exit 1; }
	tar xzf "$T" -C $O --strip-components 1 "$SF_DIR/$SF2_NAME" "$SF_DIR/COPYING"
fi
chmod 644 $O/*
[ "$(sha "$O/$SF2_NAME")" = "$SF2_SHA256" ] || { echo "fetch-soundfont: $SF2_NAME is not the one pinned" >&2; exit 1; }
