#!/bin/sh
# Writes the notices every build carries.
set -eu
cd "$(dirname "$0")/.."
P=build/parts
echo "MIDIDOS for iPhone and iPad. Copyright (C) 2026 Scoreless Music."
printf '\nIt contains the software below, under these terms.\n'
printf '\n\n==== tiny386: the processor and other parts (BSD-3-Clause)\n\n'; cat $P/tiny386/LICENSE
grep -E '\.c MIT$' parts/FILES | cut -d' ' -f1 | while read -r f; do
	printf '\n\n==== %s (MIT)\n\n' "$f"; sed -n '1,/\*\//p' "$P/$f" | tr -d '\r'
done
printf '\n\n==== ymfm: the FM chip (BSD-3-Clause)\n\n'; cat $P/ymfm/LICENSE
printf '\n\n==== Neumetik MIDI: the MIDI synthesizer (MIT)\n\n'; cat vendor/neumetik-midi/LICENSE
printf '\n\n==== The Rust standard library, in the synthesizer (MIT or Apache-2.0; used under MIT)\n\nCopyright (c) The Rust Project Contributors. The terms are those of the MIT licence above.\n'
printf '\n\n==== Fluid (R3) GM: the sound bank (MIT)\n\nCopyright (c) 2000-2002, 2008 Frank Wen and the people its README names. The terms are those of the MIT licence above.\n'
# the DOS programs that come with this build, each with the notices in its own folder
for z in build/Shipped/*.zip; do
	[ -f "$z" ] || continue
	n=$(basename "$z" .zip); printf '\n\n==== %s: a DOS program that comes with the app, a work of its own under its own terms\n' "$n"
	for t in LICENCES DOS32A OFL WATCOM; do printf '\n\n---- %s.TXT\n\n' $t; unzip -p "$z" "$n/$t.TXT" | tr -d '\r'; done
done
