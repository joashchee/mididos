#!/bin/sh
# Writes the glyph tables of the cell screen (cells.cpp) from the two BDF files in core/font: code points in rising order, and
# each glyph's rows as 16 bits with the leftmost pixel on top.
#   core/cells-font.sh > mididos_cells_font.h
set -eu
export LC_ALL=C
HERE=$(cd "$(dirname "$0")" && pwd)

table() { # file, width, height, name
	awk -v w="$2" -v h="$3" '
		$1 == "ENCODING" { cp = $2 + 0 }
		$1 == "BBX" && ($2 != w || $3 != h) && cp >= 0 { print "cells-font: a glyph that does not fill its cell" > "/dev/stderr"; exit 1 }
		$1 == "ENDCHAR" { if (cp >= 0) print cp, rows; inside = 0; next }
		inside { rows = rows (rows == "" ? "" : ",") "0x" substr($1 "00", 1, 4) }
		$1 == "BITMAP" { inside = 1; rows = "" }
	' "$1" | sort -n > "$T"
	[ -s "$T" ] || { echo "cells-font: no glyphs in $1" >&2; exit 1; }
	echo "static const uint32_t ${4}_code[] = {"; awk '{ print $1 "," }' "$T"; echo "};"
	echo "static const uint16_t ${4}_rows[][$3] = {"; awk '{ print "{" $2 "}," }' "$T"; echo "};"
}

T=$(mktemp "${TMPDIR:-/tmp}/cells-font.XXXXXX"); trap 'rm -f "$T"' EXIT
echo "// Made by core/cells-font.sh from ANSIapps Mono (MIT, core/font/LICENSE-MIT). Do not edit."
table "$HERE/font/AnsiappsMono-Regular.bdf" 8 16 font8x16
table "$HERE/font/AnsiappsMono10x20-Regular.bdf" 10 20 font10x20
