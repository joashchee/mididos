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
