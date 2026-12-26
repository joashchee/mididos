#!/bin/sh
# Tests the Apple app's own drives on this Mac: the names of the folders zips get on C:, and that DOS has both drives, from the settings
# the app writes. The second needs scripts/build-core-apple.sh macos, and is left out without it.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/mm-drives.XXXXXX"); trap 'rm -rf "$T"' EXIT
swiftc -module-cache-path "$REPO/build/modules" "$REPO/host/apple/App/Drives.swift" "$REPO/tests/drives/main.swift" -o "$T/names"
"$T/names" "$T/own"
CORE="$REPO/build/apple/dosbox_pure_libretro.dylib"
[ -f "$CORE" ] || { echo "not run: DOS with the two drives (no core built)"; exit 0; }
cc -O2 -w -I"$REPO/build/dosbox-pure/libretro-common/include" "$REPO/host/apple/Runner/runner.c" "$REPO/host/apple/SpeedTest/cli.c" -o "$T/cli"
printf '%s\n' 'print(MachineConfig(midiToHost: false).text(folder: CommandLine.arguments[1], data: CommandLine.arguments[2], program: "CALL GO.BAT"))' > "$T/main.swift"
swiftc -module-cache-path "$REPO/build/modules" "$REPO/host/apple/Sources/MididosKit/MachineConfig.swift" "$T/main.swift" -o "$T/conf"
mkdir -p "$T/with space/DOSBOOT" "$T/with space/DOSDATA"
printf 'echo program>C:\\ONC.TXT\r\necho made>D:\\OND.TXT\r\n' > "$T/with space/DOSBOOT/GO.BAT"
# signed as the app is: the recompiler needs it
printf '%s' '<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict><key>com.apple.security.cs.allow-jit</key><true/><key>com.apple.security.cs.disable-library-validation</key><true/></dict></plist>' > "$T/jit.plist"
codesign --force -s - --options runtime --entitlements "$T/jit.plist" "$T/cli" 2>/dev/null
"$T/conf" "$T/with space/DOSBOOT" "$T/with space/DOSDATA" > "$T/run.conf"
"$T/cli" "$CORE" "$T/run.conf" "$T" 10 > "$T/log" 2>&1 || true
if grep -q program "$T/with space/DOSBOOT/ONC.TXT" && grep -q made "$T/with space/DOSDATA/OND.TXT"; then echo "ok   DOS writes to C: and to D:"
else echo "FAIL DOS writes to C: and to D:"; tail -20 "$T/log"; exit 1; fi
