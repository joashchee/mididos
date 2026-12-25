#!/bin/sh
# Puts the DOS programs that come with the app into build/Shipped, from the folder MIDIDOS_SHIPPED: those in shipped/PIN, each the one pinned, and nothing else.
set -eu
cd "$(dirname "$0")/.."
O=build/Shipped; rm -rf $O; mkdir -p $O
if [ -z "${MIDIDOS_SHIPPED:-}" ]; then echo "MIDIDOS_SHIPPED is not set: no DOS program comes with this app"; exit 0; fi
grep -v -e '^#' -e '^$' shipped/PIN | while read -r name sha; do
	[ -f "$MIDIDOS_SHIPPED/$name" ] || { echo "take-shipped: $name is not in $MIDIDOS_SHIPPED" >&2; exit 1; }
	cp "$MIDIDOS_SHIPPED/$name" "$O/$name.part"
	[ "$(shasum -a 256 "$O/$name.part" | cut -d' ' -f1)" = "$sha" ] || { rm "$O/$name.part"; echo "take-shipped: $name is not the one in shipped/PIN" >&2; exit 1; }
	mv "$O/$name.part" "$O/$name"; echo "with $name"
done
