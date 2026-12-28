#!/bin/bash
# Looks into a folder that is to be given to others: the Linux host with the MIDIDOS engine. Changes nothing.   scripts/check-engine-build.sh FOLDER
# Nothing of DOSBox Pure may be in it, everything that is in it must be in its LICENCES.txt, and nothing may be there that nobody has named.
set -eu
D=${1:?the folder}; bad=0; no() { echo "FAIL $*"; bad=1; }; ok() { echo "ok   $*"; }; L=$D/LICENCES.txt; t=$(mktemp "${TMPDIR:-/tmp}/engine-build.XXXXXX"); trap 'rm -f "$t"' EXIT
for f in mididos mididos_libretro.so FluidR3_GM.sf2 LICENCES.txt; do [ -s "$D/$f" ] && ok "$f" || no "$f is missing or empty"; done
for f in $(cd "$D" && find . -type f | sed 's,^\./,,'); do case $f in mididos|mididos_libretro.so|FluidR3_GM.sf2|LICENCES.txt|README.txt|Shipped/*.zip|libSDL2-2.0.so.0) ;; *) no "$f: what is it? Not one of the files this build is made of";; esac; done
[ ! -e "$D/libSDL2-2.0.so.0" ] || grep -q 'Sam Lantinga' "$L" || no "SDL2 is in it, and its notice is not"
for x in tiny386 ymfm 'Neumetik MIDI' 'The Rust standard library' 'Fluid (R3) GM' 'ANSIapps Mono:' 'ANSIapps Mono Small' libretro.h; do grep -q "^==== $x" "$L" || no "$x is not in LICENCES.txt"; done
for z in "$D"/Shipped/*.zip; do [ ! -f "$z" ] || grep -q "^==== $(basename "$z" .zip):" "$L" || no "$(basename "$z")'s notices are not in LICENCES.txt"; done
for f in mididos mididos_libretro.so; do
	[ -f "$D/$f" ] || continue
	LC_ALL=C tr -c '[:print:]' '\n' < "$D/$f" | grep -E '.{5,}' > "$t" || true
	# "dosbox" by itself is a section of the configuration file
	if grep -i -E 'dosbox.pure|dosbox (team|staging|svn)|dosbox_pure|www\.dosbox\.com|Bernhard Schelling|Nuked|Munt|MAME' "$t" | head -3 | grep .; then no "$f has something of DOSBox Pure in it"; else ok "$f: nothing of DOSBox Pure"; fi
	! grep -q -E '/Users/|/home/[a-z]' "$t" && ok "$f: no paths of the maker's" || no "$f has a path of the maker's: $(grep -m1 -E '/Users/|/home/[a-z]' "$t")"
done
if grep -q '^==== Terms of use' "$L"; then
	! grep -q -i 'General Public License' "$L" && ok "commercial terms, and no GPL among the notices" || no "commercial terms, but the notices speak of the GPL: $(grep -m1 -i 'General Public License' "$L")"
	! grep -q '\[\[' "$L" || no "the terms have a gap in them"
else grep -q 'LicenseRef-mididos-host-exception\|The mididos host exception' "$L" && ok "the GPL with the host's exception" || no "neither terms of use nor the GPL with the exception"; fi
[ $bad = 0 ] && echo "the build is in order" || { echo "not to be given out" >&2; exit 1; }
