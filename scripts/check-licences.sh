#!/bin/sh
# Fails when a file of a part is not in parts/FILES with a permissive licence, or when any source here or there speaks of the GPL.
set -eu
cd "$(dirname "$0")/.."
bad=0
if grep -v -E '^[^ ]+ (BSD-3-Clause|MIT|public domain)( |$)' parts/FILES; then echo "check-licences: these are not permissive" >&2; bad=1; fi
for f in $(find build/parts/tiny386 build/parts/ymfm -type f ! -name .pin); do
	grep -q "^${f#build/parts/} " parts/FILES || { echo "check-licences: $f is not in parts/FILES" >&2; bad=1; }
done
if grep -rliE 'GNU (Lesser |Library )?General Public|LGPL|SPDX-License-Identifier: *[^ ]*GPL' build/parts/tiny386 build/parts/ymfm engine host app 2>/dev/null; then echo "check-licences: these name the GPL or LGPL" >&2; bad=1; fi
[ "$(head -1 vendor/neumetik-midi/LICENSE | tr -d '\r')" = 'MIT License' ] || { echo 'check-licences: vendor/neumetik-midi is not MIT' >&2; bad=1; }
# the MIT files say so themselves
for f in $(grep -E '\.c MIT$' parts/FILES | cut -d' ' -f1); do grep -q 'Permission is hereby granted' "build/parts/$f" || { echo "check-licences: no MIT text in $f" >&2; bad=1; }; done
[ $bad = 0 ] && echo "licences: all permissive"
exit $bad
