#!/bin/sh
# The source that goes with a distributed mididos: this repository at HEAD, with the core already unpacked and prepared inside,
# into build/release/mididos-VERSION-source.tar.gz. Upstream's own archive is not enough: it holds data that may not be passed
# on (NOTICE), and none of our changes. The archive builds with `make` and downloads nothing.
#   scripts/build-source.sh
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd); . "$REPO/core/PIN"
cd "$REPO"
[ -z "$(git status --porcelain)" ] || { echo "build-source: commit everything first, so that the source is the build's" >&2; exit 1; }
VERSION=$(cat VERSION); NAME=mididos-$VERSION-source
scripts/fetch-core.sh >/dev/null
W=$(mktemp -d "${TMPDIR:-/tmp}/mm-source.XXXXXX"); trap 'rm -rf "$W"' EXIT
D="$W/$NAME"; mkdir -p "$D/build" build/release
git archive HEAD | tar x -C "$D"
tar xzf "build/dosbox-pure-$DBP_COMMIT.tar.gz" -C "$D/build"
echo "$DBP_COMMIT" > "$D/build/dosbox-pure/.pin"
sh "$D/core/prepare.sh" "$D/build/dosbox-pure"
# the GPL asks every changed file to say so (section 2a): all that differ from the archive as it was fetched, so none is missed
mkdir "$W/upstream"; tar xzf "build/dosbox-pure-$DBP_COMMIT.tar.gz" -C "$W/upstream"
(cd "$D/build/dosbox-pure" && find . -type f ! -name .pin | sort) > "$W/files"
marked=0
while IFS= read -r f; do
	cmp -s "$W/upstream/dosbox-pure/$f" "$D/build/dosbox-pure/$f" && continue
	case $f in *.cpp|*.h|*.c) ;; *) echo "build-source: $f is changed and cannot take a // notice; mark it here" >&2; exit 1 ;; esac
	{ echo "// Changed by mididos, 2026: see NOTICE at the top of this archive for what and when."; cat "$D/build/dosbox-pure/$f"; } > "$W/changed"
	cat "$W/changed" > "$D/build/dosbox-pure/$f"
	marked=$((marked + 1)); echo "marked as changed: $f"
done < "$W/files"
[ "$marked" -gt 0 ] || { echo "build-source: no changed file found in the core" >&2; exit 1; }
cat > "$D/SOURCE.txt" <<END
The source of mididos $VERSION (commit $(git rev-parse HEAD)).
The core, DOSBox Pure $DBP_VERSION with our changes, is in build/dosbox-pure.
For 64-bit ARM Linux, with a C++ compiler, SDL2 and ALSA:  make
For macOS or iOS: docs/HOST.md.
END
[ ! -e "$D/build/dosbox-pure/keyb2joypad.yml" ] || { echo "build-source: the Keyb2Joypad data is still there" >&2; exit 1; }
cmp -s "$D/core/keyb2joypad-empty.cpp" "$D/build/dosbox-pure/keyb2joypad.cpp" && { echo "build-source: the change notice is missing" >&2; exit 1; }
tail -n +2 "$D/build/dosbox-pure/keyb2joypad.cpp" | cmp -s - "$D/core/keyb2joypad-empty.cpp" || { echo "build-source: the Keyb2Joypad data is still there" >&2; exit 1; }
COPYFILE_DISABLE=1 tar czf "build/release/$NAME.tar.gz" -C "$W" "$NAME"
ls -l "build/release/$NAME.tar.gz"
