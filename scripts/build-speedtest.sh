#!/bin/sh
# The speed test app for iPhone and iPad (host/apple/SpeedTest): builds the iOS core and makes the Xcode project.
# Needs Xcode and XcodeGen. To install it, open the project it names, choose your team under Signing & Capabilities, pick the
# device and press Run.
#   scripts/build-speedtest.sh           make the project
#   scripts/build-speedtest.sh check     also compile it, unsigned
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
"$REPO/scripts/build-core-apple.sh" ios
mkdir -p "$REPO/build/speedtest"
xcodegen generate --quiet --spec "$REPO/host/apple/SpeedTest/project.yml" --project "$REPO/build/speedtest" --project-root "$REPO/host/apple/SpeedTest"
if [ "${1:-}" = check ]; then
  DEVELOPER_DIR=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer} xcodebuild -quiet \
    -project "$REPO/build/speedtest/SpeedTest.xcodeproj" -target SpeedTest -sdk iphoneos -configuration Release \
    SYMROOT="$REPO/build/speedtest/products" OBJROOT="$REPO/build/speedtest/objects" CODE_SIGNING_ALLOWED=NO build
fi
echo "open $REPO/build/speedtest/SpeedTest.xcodeproj"
