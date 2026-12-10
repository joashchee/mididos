#!/bin/sh
# Fetches DOSBox Pure at the pinned commit (core/PIN), checks its hash and unpacks it to build/dosbox-pure.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd); . "$REPO/core/PIN"
B="$REPO/build"; TAR="$B/dosbox-pure-$DBP_COMMIT.tar.gz"
mkdir -p "$B"
if [ ! -f "$TAR" ]; then curl -sSfL -o "$TAR.part" "$DBP_URL"; mv "$TAR.part" "$TAR"; fi
if command -v sha256sum >/dev/null 2>&1; then H=$(sha256sum "$TAR"); else H=$(shasum -a 256 "$TAR"); fi
[ "${H%% *}" = "$DBP_SHA256" ] || { echo "fetch-core: wrong hash for $TAR (${H%% *})" >&2; exit 1; }
if [ "$(cat "$B/dosbox-pure/.pin" 2>/dev/null || true)" != "$DBP_COMMIT" ]; then
  rm -rf "$B/dosbox-pure"; tar xzf "$TAR" -C "$B"; echo "$DBP_COMMIT" > "$B/dosbox-pure/.pin"
fi
"$REPO/core/prepare.sh" "$B/dosbox-pure"
echo "$B/dosbox-pure"
