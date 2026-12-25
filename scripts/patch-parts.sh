#!/bin/sh
# Our changes to the fetched parts (NOTICE says them): tiny386 stops where it would take an interrupt when the trap flag is set too, so that
# engine/cpu.c can give the debug interrupt after each instruction. Then parts/tiny386.patch. Argument: the folder with the parts.
set -eu
T=$1/tiny386
for f in i386.c fast/fast.h fast/fast_ops.h fast/fast_verify.h; do
	sed -i.was -e 's/(cpu->intr && (cpu->flags & IF))/((cpu->intr \&\& (cpu->flags \& IF)) || (cpu->flags \& TF))/g' -e 's/if (cpu->intr && (cpu->flags & IF))/if ((cpu->intr \&\& (cpu->flags \& IF)) || (cpu->flags \& TF))/g' "$T/$f"
	grep -q 'cpu->flags & TF))' "$T/$f" || { echo "patch-parts: $f has changed; look at it again" >&2; exit 1; }
	rm "$T/$f.was"
	{ echo '// Changed by MIDIDOS, 2026-12-25 (scripts/patch-parts.sh): it stops for the trap flag as for an interrupt.'; cat "$T/$f"; } > "$T/$f.new"; mv "$T/$f.new" "$T/$f"
done
patch -s -p1 -d "$T" < parts/tiny386.patch
