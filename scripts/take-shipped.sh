#!/bin/sh
# Copies the DOS programs that come with the Mac app into FOLDER, from the folder MIDIDOS_SHIPPED names: those in shipped/PIN, each the one
# pinned, and nothing else. Their notices go to stdout, for LICENCES.txt.
#   scripts/take-shipped.sh FOLDER >> LICENCES.txt
set -eu
export LC_ALL=C
cd "$(dirname "$0")/.."; O=${1:?usage: take-shipped.sh FOLDER}
rm -rf "$O"
if [ "${MIDIDOS_SHIPPED:-none}" = none ]; then echo "MIDIDOS_SHIPPED names no folder: no DOS program comes with this app" >&2; exit 0; fi
mkdir -p "$O"
grep -v -e '^#' -e '^$' shipped/PIN > "$O/list"
while read -r name sha; do
	[ -f "$MIDIDOS_SHIPPED/$name" ] || { echo "take-shipped: $name is not in $MIDIDOS_SHIPPED" >&2; exit 1; }
	[ "$(shasum -a 256 "$MIDIDOS_SHIPPED/$name" | cut -d' ' -f1)" = "$sha" ] || { echo "take-shipped: $name is not the one in shipped/PIN" >&2; exit 1; }
	cp "$MIDIDOS_SHIPPED/$name" "$O/$name"; chmod 644 "$O/$name"; n=${name%.zip}
	printf '\n\n============================================================\n%s: a DOS program that comes with this app, a work of its own under its own terms\n============================================================\n' "$n"
	for t in LICENCES DOS32A OFL WATCOM; do printf '\n---- %s.TXT\n\n' "$t"; unzip -p "$O/$name" "$n/$t.TXT" | tr -d '\r'; done
	echo "with $name" >&2
done < "$O/list"
rm "$O/list"
