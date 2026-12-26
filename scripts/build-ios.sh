#!/bin/sh
# The iPad and iPhone app: builds the iOS core and makes the Xcode project. Needs Xcode and XcodeGen. To install it, open the
# project it names, choose a team under Signing & Capabilities, pick the device and press Run.
#   scripts/build-ios.sh            make the project
#   scripts/build-ios.sh check      instead, compile and link every source for a device, unsigned, without Xcode or XcodeGen
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
cd "$REPO"
W="$REPO/build/ios"
scripts/build-core-apple.sh ios
mkdir -p "$W/Assets.xcassets/AppIcon.appiconset"
scripts/licences.sh build/dosbox-pure > "$W/LICENCES.txt"
cp host/apple/icon/mididos-ios-1024.png "$W/Assets.xcassets/AppIcon.appiconset/"
echo '{"info":{"author":"xcode","version":1}}' > "$W/Assets.xcassets/Contents.json"
echo '{"images":[{"filename":"mididos-ios-1024.png","idiom":"universal","platform":"ios","size":"1024x1024"}],"info":{"author":"xcode","version":1}}' \
  > "$W/Assets.xcassets/AppIcon.appiconset/Contents.json"
if [ "${1:-}" = check ]; then
  export DEVELOPER_DIR=${DEVELOPER_DIR:-/Applications/Xcode.app/Contents/Developer}
  SDK=$(xcrun --sdk iphoneos --show-sdk-path)
  O="$W/check"; mkdir -p "$O"
  for c in host/apple/Runner/runner.c host/linux/report.c host/apple/Unpack/unpack.c; do
    xcrun --sdk iphoneos clang -target arm64-apple-ios16.0 -isysroot "$SDK" -O2 -Wall -Wextra -Wno-unused-parameter \
      -Ibuild/dosbox-pure/libretro-common/include -c "$c" -o "$O/$(basename "$c" .c).o"
  done
  xcrun --sdk iphoneos swiftc -target arm64-apple-ios16.0 -sdk "$SDK" -O -parse-as-library -module-name mididos \
    -module-cache-path "$O/modules" -import-objc-header host/apple/App/bridge.h host/apple/App/*.swift \
    host/apple/Sources/MididosKit/*.swift "$O/runner.o" "$O/report.o" "$O/unpack.o" -o "$O/mididos"
  echo "compiled and linked: $O/mididos"
  exit 0
fi

MIDIDOS_VERSION=$(cat VERSION) xcodegen generate --quiet --spec host/apple/ios/project.yml --project "$W" --project-root host/apple/ios
echo "open $W/mididos.xcodeproj"
