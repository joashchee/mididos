#!/bin/sh
# Fetches the parts named in parts/PIN, checks their hashes, and unpacks only the files parts/FILES lists into build/parts.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/parts
grep -v '^#' parts/PIN | while read -r name commit sha url; do
	tar=build/parts/$name.tar.gz
	[ -f "$tar" ] || { curl -sSfL "$url" -o "$tar.part"; mv "$tar.part" "$tar"; }
	[ "$(shasum -a 256 "$tar" | cut -d' ' -f1)" = "$sha" ] || { echo "fetch-parts: wrong hash for $tar" >&2; exit 1; }
	want="$commit $(cat parts/FILES scripts/patch-parts.sh parts/tiny386.patch | shasum -a 256 | cut -d' ' -f1)"
	[ "$(cat "build/parts/$name/.pin" 2>/dev/null || true)" = "$want" ] && continue
	rm -rf "build/parts/$name"; mkdir -p "build/parts/$name"
	grep "^$name/" parts/FILES | cut -d" " -f1 | sed "s,^$name/,$name-$commit/," > "build/parts/$name.list"
	tar xzf "$tar" -C "build/parts/$name" --strip-components 1 -T "build/parts/$name.list"
	[ "$name" != tiny386 ] || sh scripts/patch-parts.sh build/parts
	echo "$want" > "build/parts/$name/.pin"
done
