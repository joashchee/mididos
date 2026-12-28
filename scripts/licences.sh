#!/bin/sh
# Writes the one text file every distributed copy of mididos carries: what it is made of, the GPL, and the notices of the code
# inside the core, taken from that code's own headers.
#   scripts/licences.sh CORE_SOURCE_DIR > LICENCES.txt
set -eu
export LC_ALL=C   # the core's headers are not all UTF-8
REPO=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:?usage: licences.sh CORE_SOURCE_DIR}
VERSION=$(cat "$REPO/VERSION")

title() { printf '\n\n============================================================\n%s\n============================================================\n\n' "$1"; }
# the lines of a file between two patterns, and a failure when the first is not there (an updated core moved its notice)
part() { # file, first line's pattern, last line's pattern
	out=$(sed -n "/$2/,/$3/{p;/$3/q;}" "$SRC/$1" | tr -d '\r')
	[ -n "$out" ] || { echo "licences: no notice found in $1" >&2; exit 1; }
	printf '%s\n' "$out"
}

cat <<END
mididos $VERSION, a DOS host for sound and MIDI. Copyright (C) 2026 Scoreless Music.

mididos is free software: you may use it, copy it, change it and pass it on under the GNU General Public License, version 2 or
(at your option) any later version. It comes with no warranty. The licence is below.

Its complete source code, with the scripts that build it, is free to download at
https://github.com/joashchee/mididos
This version's is at https://github.com/joashchee/mididos/releases/tag/v$VERSION ; a released version has it there as one file,
mididos-$VERSION-source.tar.gz.

It is built on DOSBox Pure by Bernhard Schelling, which is built on DOSBox by the DOSBox team.
END
title "What it is made of"
cat "$REPO/NOTICE"
title "GNU General Public License, version 2"
cat "$REPO/LICENSE"
title "The mididos host exception, for the files that name it"
cat "$REPO/LICENSE-EXCEPTION"
title "ANSIapps Mono, the font of the cell screen (MIT)"
cat "$REPO/core/font/LICENSE-MIT"
title "ANSIapps Mono Small, the letters the Linux host draws over the picture (MIT)"
cat "$REPO/host/linux/font/LICENSE-MIT"
title "Fluid (R3) GM, the built-in synthesizer's sound bank (MIT)"
echo "FluidR3_GM.sf2, from Debian's fluid-soundfont 3.1 (soundfont/PIN). Its README credits:"
sed -n '/constructed in part/,/Ethan Winer/p' "$REPO/build/soundfont/README" 2>/dev/null || \
  printf 'samples in the public domain and recordings by Frank Wen, with Suren M. Seron, Scott Hanan, Steve Aupperle, Chris Gillman,\nAlex Taubr, Chris Prola, Andrew Klenk, Winfried Hubbe, Dylan, Tim, Gort, Uros Katic and Ethan Winer.\n'
echo
cat <<'MIT'
Copyright (c) 2000-2002, 2008 Frank Wen <getfrank@gmail.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files
(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify,
merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
MIT
title "Neumetik MIDI, the built-in synthesizer (MIT)"
cat "$REPO/vendor/neumetik-midi/LICENSE"
title "Inside Neumetik MIDI: the music-as-text readers (not used by mididos, in its source)"
printf 'sakuramml-rust: Copyright (c) 2022 kujirahand, MIT.\nSiON: Copyright (c) 2008-2016 keim, MIT.\nFlMML on HTML5 (BSD-3-Clause):\n'
sed -n '/Copyright (c) 2015, argentum384/,/POSSIBILITY OF SUCH DAMAGE/p' "$REPO/vendor/neumetik-midi/src/text/flmml.rs" | sed 's,^// \{0\,1\},,'
title "The Rust standard library, in the built-in synthesizer (MIT or Apache-2.0; used under MIT)"
printf 'Copyright (c) The Rust Project Contributors. Permission is hereby granted, free of charge, to any person obtaining a copy of\nthis software, under the terms of the MIT licence, whose text is the same as Neumetik MIDI'"'"'s above but for the holder.\n'
title "DOSBox: authors"
cat "$SRC/DOSBOX-AUTHORS"
title "DOSBox: thanks"
cat "$SRC/DOSBOX-THANKS"
title "Nuked OPL3 (LGPL-2.1-or-later, used under the GPL above)"
part src/hardware/nukedopl3.cpp 'Nuked OPL3' '\*\/'
title "Munt MT-32 emulation (LGPL-2.1-or-later, used under the GPL above)"
part src/gui/mt32emu.h 'Copyright' '\*\/'
title "Nuked-SC55 (GPL-2.0-or-later)"
part src/hardware/nukedsc55.cpp 'Copyright' '\*\/'
title "TinySoundFont (MIT)"
part src/gui/tsf.h 'LICENSE (MIT)' '\*\/'
title "libretro API (MIT)"
part libretro-common/include/libretro.h 'Copyright' '\*\/'
title "SIMD Everywhere (MIT)"
part src/cpu/core_dynrec/simde_x86_mmx.h 'SIMD Everywhere' '\*\/'
title "3dfx Voodoo emulation by Aaron Giles (BSD)"
part src/hardware/voodoo.cpp 'Portion of this software' 'POSSIBILITY OF SUCH DAMAGE'
title "MAME sound chips: SAA1099 (Juergen Buchmueller, Manuel Abadia) and SN76496 (Nicola Salmoria), BSD-3-Clause"
part src/hardware/mame/saa1099.cpp 'copyright-holders' 'copyright-holders'
part src/hardware/mame/sn76496.cpp 'copyright-holders' 'copyright-holders'
cat <<'END'

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following
conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following
   disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products
   derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING,
BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
END
