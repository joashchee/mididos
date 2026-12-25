#!/bin/sh
# The x86 Validation Suite (MIT, github.com/alfishe/ao486-x86-validation-suite), fetched at a commit and hash, never kept here: 34 groups of processor and FPU tests.
# One change: its protected-mode stack is 90000h above the program, which is video memory for one that starts above 64 KB, as ours do; 70000h instead.
set -eu
cd "$(dirname "$0")/.."; sh scripts/fetch-parts.sh; make -s -j4
C=de67351b0f14acace5518427d68d8c8e0f92845d; H=0153debfd0771932cbde4aa8f8cac80b02181b22fb87086ab3566c49b3149c0e; T=build/x86val; Z=build/x86val-$C.tar.gz
[ -f $Z ] || { curl -sSfL "https://codeload.github.com/alfishe/ao486-x86-validation-suite/tar.gz/$C" -o $Z.part; mv $Z.part $Z; }
[ "$(shasum -a 256 $Z | cut -d' ' -f1)" = $H ] || { echo "x86val: wrong hash" >&2; exit 1; }
rm -rf $T; mkdir -p $T/s $T/c $T/d; tar xzf $Z -C $T/s --strip-components 1
sed -i.was 's/^PM32_STACK_TOP .*/PM32_STACK_TOP equ 0x00070000/' $T/s/src/core/pm32.asm
nasm -f bin -I$T/s/include/ -I$T/s/src/ -o $T/c/X86VAL.COM $T/s/src/main.asm; printf '@echo off\r\nX86VAL > D:\\OUT.TXT\r\n' > $T/c/R.BAT
build/host/run -t 20 -d $T/d $T/c 'C:\R.BAT' > $T/log.txt 2>&1 || true
tr -d '\r' < $T/d/OUT.TXT | grep FAIL && exit 1
tr -d '\r' < $T/d/OUT.TXT | grep -q '^Passed: *34$' || { echo "FAIL x86val: it did not reach its end"; exit 1; }
echo "PASS x86 Validation Suite, 34 groups"
