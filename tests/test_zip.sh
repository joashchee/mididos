#!/bin/sh
# Tests the Apple app's unzipping (host/apple/App/Zip.swift) on this Mac, with good zips and hostile ones.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/mm-zip.XXXXXX"); trap 'rm -rf "$T"' EXIT
swiftc -module-cache-path "$T/modules" "$REPO/host/apple/App/Zip.swift" "$REPO/tests/zip/main.swift" -o "$T/unzip-test"
python3 "$REPO/tests/zip/make.py" "$T"
failed=0
chk() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; failed=1; fi; }
un() { rm -rf "$T/out"; mkdir "$T/out"; "$T/unzip-test" "$T/$1.zip" "$T/out/in" > "$T/why" 2>&1; }

chk "a good zip unpacks, deflated, stored, empty and in folders" \
	"un good && [ \"\$(grep -c hello '$T/out/in/GAME/PLAY.BAT')\" = 500 ] && cmp -s '$T/out/in/GAME/PLAY.BAT' '$T/out/in/GAME/DATA/STORED.DAT' && [ -f '$T/out/in/EMPTY.TXT' ] && [ ! -s '$T/out/in/EMPTY.TXT' ]"
for bad in up deep root back link; do
	chk "a zip that reaches outside its folder is refused, and leaves nothing ($bad)" \
		"! un $bad && grep -q 'outside' '$T/why' && [ -z \"\$(ls '$T/out')\" ] && [ ! -e '$T/OUTSIDE.TXT' ]"
done
chk "a zip cut short is refused" "! un cut && grep -q damaged '$T/why' && [ -z \"\$(ls '$T/out')\" ]"
chk "a zip that lies about a size is refused, and leaves nothing" "! un liar && grep -q damaged '$T/why' && [ -z \"\$(ls '$T/out')\" ]"
exit $failed
