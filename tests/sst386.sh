#!/bin/sh
# The SingleStepTests of a real 386 in real mode (github.com/SingleStepTests/80386: data in the public domain, code MIT), fetched at a commit and hash, never kept
# here: 1.76 million instructions, each by the interpreter, the fast path and its blocks (tests/sst386.c says what is left out). 600 MB, once; a minute at most.
set -eu
cd "$(dirname "$0")/.."; sh scripts/fetch-parts.sh; make -s build/host/sst386
C=96d4dca7dca4111928391204e0bec7b15ebae757; H=111252a8544fb523ec518a94f349ab1d1f8c45fa2c6062cd99388e8ba9fc2dda; T=build/sst386
if [ "$(cat $T/.pin 2>/dev/null || true)" != $C ]; then
	Z=build/sst386.tar.gz; curl -sSfL "https://codeload.github.com/SingleStepTests/80386/tar.gz/$C" -o $Z
	[ "$(shasum -a 256 $Z | cut -d' ' -f1)" = $H ] || { echo "sst386: wrong hash" >&2; exit 1; }
	rm -rf $T; mkdir -p $T; tar xzf $Z -C $T --strip-components 2 "80386-$C/v1_ex_real_mode"; rm $Z; echo $C > $T/.pin
fi
L=build/sst386-log; rm -rf $L; mkdir -p $L
ls $T/*.gz | xargs -P 4 -n 40 sh -c 'build/host/sst386 "$@" > build/sst386-log/$$.txt || exit 1' run || { cat $L/*.txt | grep -A 3 '^BAD'; echo "FAIL SingleStepTests 80386"; exit 1; }
[ "$(cat $L/*.txt | grep -c '^ok')" = 941 ] || { echo "FAIL SingleStepTests 80386: not all files ran"; exit 1; }
echo "PASS SingleStepTests 80386 ($(cat $L/*.txt | awk '/^ok/ {n += $3} END {print n}') tests, three ways)"
