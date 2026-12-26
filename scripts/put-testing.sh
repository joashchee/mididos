#!/bin/bash
# Builds MIDIDOS Test once and installs it on every connected iPhone and iPad. MIDIDOS_TESTING and MIDIDOS_SHIPPED as for scripts/build-app.sh. For the maker's own devices.
# The first time on a new device: unlock it, trust this Mac, and from iOS 16 on turn on Developer Mode (Settings, Privacy & Security).
set -eu
cd "$(dirname "$0")/.."
: "${MIDIDOS_TESTING:?the folder with TESTS.tsv}"
found=$(sh scripts/devices.sh); [ -n "$found" ] || { echo "put-testing: no iPhone or iPad is connected" >&2; exit 1; }
scripts/build-app.sh
L=build/ios-testing/build.log; echo "Building, a few minutes the first time ($L)"
build() { xcodebuild -project build/ios-testing/mididos-testing.xcodeproj -scheme mididos -configuration Release -destination "$1" -derivedDataPath build/ios-testing/derived -allowProvisioningUpdates "${@:2}" -quiet build > "$L" 2>&1 ||
	{ grep -E "(^|: )error:" "$L" | sort -u | head -20 >&2; echo "put-testing: not built; all of it is in $L" >&2; exit 1; }; }
build 'generic/platform=iOS'
A=build/ios-testing/derived/Build/Products/Release-iphoneos/MIDIDOS.app; bad=0; n=0
while read -r how D udid; do
	# a device the signature does not name yet is made known to the team first
	if [ "$udid" != - ] && ! grep -aq "$udid" $A/embedded.mobileprovision; then echo "making $udid known to the team"; build "id=$udid" -allowProvisioningDeviceRegistration; fi
	if [ "$how" = new ]; then xcrun devicectl device install app --device "$D" "$A" >/dev/null </dev/null && ok=1 || ok=0
	else ios-deploy --id "$D" --bundle "$A" --no-wifi >build/ios-testing/install.log 2>&1 </dev/null && ok=1 || { ok=0; tail -3 build/ios-testing/install.log >&2; }; fi
	if [ $ok = 1 ]; then echo "installed on $D"; n=$((n + 1)); else echo "put-testing: not installed on $D" >&2; bad=1; fi
done <<< "$found"
[ $bad = 0 ] && echo "Done: MIDIDOS Test is on all $n connected devices." || echo "$n installed, not all: unlock the others, tap Trust, from iOS 16 on turn on Developer Mode, and run this again."
exit $bad
