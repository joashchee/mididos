#!/bin/sh
# Fetches DOSBox Pure at the pinned commit (core/PIN), checks its hash and unpacks it to build/dosbox-pure with our changes (core/prepare.sh).
# It is unpacked anew when the pin or anything of ours in core/ is another than the tree was made with. One run at a time: others wait.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd); . "$REPO/core/PIN"
B="$REPO/build"; TAR="$B/dosbox-pure-$DBP_COMMIT.tar.gz"
mkdir -p "$B"
LOCK="$B/.fetch-core.lock"; n=0
until mkdir "$LOCK" 2>/dev/null; do
  n=$((n + 1)); [ "$n" -le 300 ] || { echo "fetch-core: another run has held $LOCK for 5 minutes; delete it if none is running" >&2; exit 1; }
  sleep 1
done
trap 'rmdir "$LOCK"' EXIT; trap 'exit 1' HUP INT TERM
sum() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
if [ ! -f "$TAR" ]; then curl -sSfL -o "$TAR.part" "$DBP_URL"; mv "$TAR.part" "$TAR"; fi
H=$(sum "$TAR")
[ "${H%% *}" = "$DBP_SHA256" ] || { echo "fetch-core: wrong hash for $TAR (${H%% *})" >&2; exit 1; }
OURS=$(cd "$REPO/core" && sum PIN *.sh *.patch *.cpp *.h font/*.bdf | sum); MADE_WITH="$DBP_COMMIT ${OURS%% *}"
if [ "$(cat "$B/dosbox-pure/.pin" 2>/dev/null || true)" != "$MADE_WITH" ]; then
  rm -rf "$B/dosbox-pure"; tar xzf "$TAR" -C "$B"
fi
"$REPO/core/prepare.sh" "$B/dosbox-pure"
echo "$MADE_WITH" > "$B/dosbox-pure/.pin"
echo "$B/dosbox-pure"
