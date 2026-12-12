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
# the GPL asks every changed file to say so (section 2a)
for f in keyb2joypad.cpp dosbox_pure_libretro.cpp src/dos/dos.cpp src/dos/dos_execute.cpp src/dos/mididos_lfn.cpp \
         src/cpu/core_dynrec/operators.h src/hardware/mpu401.cpp src/cpu/dyn_cache.h src/cpu/core_dynrec.cpp src/cpu/core_dynrec/risc_armv8le.h \
         src/dos/dos_misc.cpp src/dos/mididos_cells.cpp; do
	[ -f "$D/build/dosbox-pure/$f" ] || { echo "build-source: $f is gone from the core; update this list" >&2; exit 1; }
	{ echo "// Changed by mididos, 2026: see NOTICE at the top of this archive for what and when."; cat "$D/build/dosbox-pure/$f"; } > "$W/changed"
	cat "$W/changed" > "$D/build/dosbox-pure/$f"
done
cat > "$D/SOURCE.txt" <<END
The source of mididos $VERSION (commit $(git rev-parse HEAD)).
The core, DOSBox Pure $DBP_VERSION with our changes, is in build/dosbox-pure.
For 64-bit ARM Linux, with a C++ compiler, SDL2 and ALSA:  make
For macOS or iOS: README.md.
END
[ ! -e "$D/build/dosbox-pure/keyb2joypad.yml" ] || { echo "build-source: the Keyb2Joypad data is still there" >&2; exit 1; }
cmp -s "$D/core/keyb2joypad-empty.cpp" "$D/build/dosbox-pure/keyb2joypad.cpp" && { echo "build-source: the change notice is missing" >&2; exit 1; }
tail -n +2 "$D/build/dosbox-pure/keyb2joypad.cpp" | cmp -s - "$D/core/keyb2joypad-empty.cpp" || { echo "build-source: the Keyb2Joypad data is still there" >&2; exit 1; }
COPYFILE_DISABLE=1 tar czf "build/release/$NAME.tar.gz" -C "$W" "$NAME"
ls -l "build/release/$NAME.tar.gz"
