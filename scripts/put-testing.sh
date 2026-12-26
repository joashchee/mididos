#!/bin/bash
# Builds MIDIDOS Test once and installs it on every connected iPhone and iPad. MIDIDOS_TESTING and MIDIDOS_SHIPPED as for scripts/build-app.sh. For the maker's own devices.
# The first time on a new device: unlock it, trust this Mac, and turn on Developer Mode (Settings, Privacy & Security).
set -eu
cd "$(dirname "$0")/.."
: "${MIDIDOS_TESTING:?the folder with TESTS.tsv}"
found=$(sh scripts/devices.sh); [ -n "$found" ] || { echo "put-testing: no iPhone or iPad is connected" >&2; exit 1; }
scripts/build-app.sh
echo "Building, a few minutes the first time"
xcodebuild -project build/ios-testing/mididos-testing.xcodeproj -scheme mididos -configuration Release -destination 'generic/platform=iOS' -derivedDataPath build/ios-testing/derived -allowProvisioningUpdates -quiet build
A=build/ios-testing/derived/Build/Products/Release-iphoneos/MIDIDOS.app; bad=0
for D in $found; do if xcrun devicectl device install app --device "$D" "$A" >/dev/null; then echo "installed on $D"; else echo "put-testing: not installed on $D" >&2; bad=1; fi; done
exit $bad
