#!/bin/sh
# The one text file that goes with a build of the Linux host and the MIDIDOS engine (make ENGINE=1), which has nothing of DOSBox Pure in it.
#   scripts/licences-engine.sh ENGINE_FOLDER gpl          the host under the GPL with its exception
#   scripts/licences-engine.sh ENGINE_FOLDER TERMS.txt    the host and the engine under these terms of the copyright holder's
# ENGINE_FOLDER: the engine's own source with its parts fetched; its own scripts/licences.sh says what the engine is made of. SDL_NOTICE=FILE: the notice of the SDL2 that is
# in the build, when it is (scripts/check-engine-build.sh looks).
set -eu
export LC_ALL=C
REPO=$(cd "$(dirname "$0")/.." && pwd); E=${1:?the folder of the engine}; TERMS=${2:?gpl, or the file with the terms}
[ -f "$E/scripts/licences.sh" ] && [ -d "$E/build/parts/tiny386" ] || { echo "licences-engine: $E is not the engine with its parts" >&2; exit 1; }
[ "$TERMS" = gpl ] || [ -s "$TERMS" ] || { echo "licences-engine: no terms at $TERMS" >&2; exit 1; }
title() { printf '\n\n==== %s\n\n' "$1"; }
echo "MIDIDOS $(cat "$REPO/VERSION"). Copyright (C) 2026 Scoreless Music. All rights reserved, but for what is said below."
if [ "$TERMS" = gpl ]; then
	title "The program that shows, plays and takes the keys (GPL-2.0-or-later, with an exception)"
	echo "Its source is at https://github.com/joashchee/mididos , in host/linux and host/synth. The engine it loads is not under the GPL."
	echo; cat "$REPO/LICENSE-EXCEPTION"; title "GNU General Public License, version 2"; cat "$REPO/LICENSE"
else title "Terms of use"; cat "$TERMS"; fi
printf '\n\nMIDIDOS contains the software below, under these terms.\n'
# the engine's, the synthesizer's, the bank's and the DOS programs', as its own branch writes them; without its first lines, which are for the app
(cd "$E" && sh scripts/licences.sh) | awk '/^==== /{on=1} on'
title "ANSIapps Mono Small: the letters over the picture (MIT)"; cat "$REPO/host/linux/font/LICENSE-MIT"
title "libretro.h: the calls between the program and its engine (MIT)"; sed -n '1,/\*\//p' "$REPO/vendor/libretro/libretro.h"
if [ -n "${SDL_NOTICE:-}" ]; then title "SDL2 (zlib and others, as it says)"; cat "$SDL_NOTICE"; else title "SDL2"; echo "Not in this build: the system's own is used, under its own licence (zlib)."; fi
title "Used as the system has them, and not in this build"; echo "The C and C++ libraries and, on Linux, ALSA's (LGPL-2.1-or-later)."
