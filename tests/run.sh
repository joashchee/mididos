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
