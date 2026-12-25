#!/bin/sh
# Builds the engine and runs our own DOS test programs in it. Needs nasm.
set -eu
cd "$(dirname "$0")/.."
sh scripts/fetch-parts.sh; sh scripts/check-licences.sh; make -s -j4
sh scripts/licences.sh > build/LICENCES.txt; [ "$(grep -c '^====' build/LICENCES.txt)" -ge 10 ]
T=build/test; rm -rf $T; mkdir -p $T/c $T/d "$T/c/A long folder name"
nasm -f bin tests/programs/basics.asm -o $T/c/BASICS.COM
build/host/run -t 20 -d $T/d -p $T/basics.ppm $T/c 'C:\BASICS.COM' || { echo "FAIL basics: check $?"; exit 1; }
[ "$(cat $T/d/TEST.TXT)" = hello ] || { echo "FAIL the file on D:"; exit 1; }
echo "PASS basics"
nasm -f bin tests/programs/keys.asm -o $T/c/KEYS.COM
build/host/run -t 10 -s 0.5 -k "1E 30 1C" $T/c 'C:\KEYS.COM' || { echo "FAIL keys"; exit 1; }
echo "PASS keys"
nasm -f bin tests/programs/divide.asm -o $T/c/DIVIDE.COM
build/host/run -t 10 $T/c 'C:\DIVIDE.COM' || { echo "FAIL divide"; exit 1; }
echo "PASS divide"
nasm -f bin tests/programs/midi.asm -o $T/c/MIDI.COM
build/host/run -t 10 -m own -o $T/midi.txt -w $T/midi.raw $T/c 'C:\MIDI.COM' || { echo "FAIL midi"; exit 1; }
# the chord is heard and not at full scale
od -An -v -t d2 $T/midi.raw | awk '{for (i=1;i<=NF;i++) {x=$i<0?-$i:$i; if (x>m) m=x}} END {exit !(m>1000 && m<32000)}' || { echo "FAIL midi: the level"; exit 1; }
[ "$(head -9 $T/midi.txt | tr '\n' ',')" = "C0 00,90 3C 64,F8,90 40 64,F8,F0 7E 7F F7,F1 05,E0 00 40,B0 40 00," ] || { echo "FAIL midi: the messages"; cat $T/midi.txt; exit 1; }
[ "$(tail -1 $T/midi.txt)" = "BF 78 00" ] || { echo "FAIL midi: notes are left sounding"; exit 1; }
echo "PASS midi"
nasm -f bin tests/programs/bench.asm -o $T/BENCH.COM; python3 scripts/bench-com.py $T/BENCH.COM | cmp -s - engine/bench_com.h || { echo "FAIL bench: engine/bench_com.h is not tests/programs/bench.asm's"; exit 1; }
build/host/run bench $T > $T/bench.txt 2>/dev/null || { echo "FAIL bench"; exit 1; }
echo "PASS bench ($(cat $T/bench.txt))"
make -s build/host/again; build/host/again $T/c $T/d 2>/dev/null || exit 1
echo "PASS 24 machines one after another"
if command -v swiftc >/dev/null 2>&1; then
	rm -rf $T/bundles; python3 tests/make_bundles.py $T/bundles
	X=/Applications/Xcode.app/Contents/Developer; S=$X/Toolchains/XcodeDefault.xctoolchain/usr/bin/swiftc
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library app/Zip.swift app/Bundles.swift tests/install_test.swift -o $T/bundles-test
	$T/bundles-test $T/bundles > $T/bundles.log || { grep FAIL $T/bundles.log; exit 1; }
	echo "PASS bundles ($(grep -c PASS $T/bundles.log) checks)"
	$S -sdk $X/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk -target arm64-apple-macos13.0 -module-cache-path build/modules -parse-as-library app/MIDIWire.swift tests/midi_wire_test.swift -o $T/wire-test
	$T/wire-test || exit 1
fi
