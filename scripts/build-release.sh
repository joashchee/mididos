#!/bin/sh
# The macOS app, universal, for direct download: built, signed with the Developer ID with the hardened runtime, notarized,
# stapled and zipped into build/release, with the source archive that must go beside it. Installs to ~/Applications.
#   scripts/build-release.sh                       a release (commit first)
#   MIDIDOS_SHIPPED=FOLDER ...                     with the DOS programs of shipped/PIN, from that folder; a signed
#                                                  release refuses to be made without them (MIDIDOS_SHIPPED=none: meant so)
#   MIDIDOS_UNSIGNED=1 scripts/build-release.sh    signed ad hoc, for trying on this Mac only
# APPLE_SIGNING_IDENTITY, MIDIDOS_NOTARY_PROFILE (default scorelessmusic) and MIDIDOS_NO_INSTALL change the rest.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
cd "$REPO"
VERSION=$(cat VERSION)
OUT="$REPO/build/release"; APP="$OUT/mididos.app"; W="$REPO/build/macos"
PROFILE=${MIDIDOS_NOTARY_PROFILE:-scorelessmusic}
UNSIGNED=${MIDIDOS_UNSIGNED:-}
# Tauri-style notarization variables are never used here
unset APPLE_ID APPLE_PASSWORD APPLE_TEAM_ID 2>/dev/null || true
fail() { echo "build-release: $*" >&2; exit 1; }

# everything signing needs, checked before the long build
if [ -z "$UNSIGNED" ]; then
  IDENTITY=${APPLE_SIGNING_IDENTITY:-$(security find-identity -v -p codesigning | sed -n 's/.*"\(Developer ID Application: [^"]*\)".*/\1/p' | head -1)}
  [ -n "$IDENTITY" ] || fail "no Developer ID Application certificate in the keychain (MIDIDOS_UNSIGNED=1 builds without one)"
  xcrun notarytool history --keychain-profile "$PROFILE" >/dev/null 2>&1 \
    || fail "no notarytool profile '$PROFILE'. Set it up once in Terminal: xcrun notarytool store-credentials $PROFILE"
  [ -n "${MIDIDOS_SHIPPED:-}" ] || fail "MIDIDOS_SHIPPED is not set: name the folder of the DOS programs that come with the app (or none)"
  [ -z "$(git status --porcelain)" ] || fail "commit everything first, so that the source archive is the app's source"
fi

scripts/build-core-apple.sh macos
scripts/build-core-apple.sh macos-intel
CORE_SRC="$REPO/build/dosbox-pure"
rm -rf "$W" "$APP"
mkdir -p "$W" "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Resources"
SDK=$(xcrun --sdk macosx --show-sdk-path)
for arch in arm64 x86_64; do
  mkdir -p "$W/$arch"
  for c in host/apple/Runner/runner.c host/linux/report.c host/apple/Unpack/unpack.c; do
    xcrun clang -arch $arch -mmacosx-version-min=13.0 -isysroot "$SDK" -O2 -Wall -Wextra -Wno-unused-parameter \
      -I"$CORE_SRC/libretro-common/include" -ffile-prefix-map="$REPO"=. -c "$c" -o "$W/$arch/$(basename "$c" .c).o"
  done
  xcrun swiftc -target $arch-apple-macos13.0 -sdk "$SDK" -O -parse-as-library -module-name mididos \
    -module-cache-path "$W/modules" -file-prefix-map "$REPO"=. \
    -import-objc-header host/apple/App/bridge.h host/apple/App/*.swift host/apple/Sources/MididosKit/*.swift \
    "$W/$arch/runner.o" "$W/$arch/report.o" "$W/$arch/unpack.o" -o "$W/$arch/mididos"
  strip -S "$W/$arch/mididos"
done
lipo -create "$W/arm64/mididos" "$W/x86_64/mididos" -output "$APP/Contents/MacOS/mididos"
lipo -create build/apple/dosbox_pure_libretro.dylib build/apple/intel/dosbox_pure_libretro.dylib \
  -output "$APP/Contents/Frameworks/dosbox_pure_libretro.dylib"
cp host/apple/icon/mididos.icns "$APP/Contents/Resources/"
scripts/licences.sh "$CORE_SRC" > "$APP/Contents/Resources/LICENCES.txt"
scripts/take-shipped.sh "$APP/Contents/Resources/Shipped" >> "$APP/Contents/Resources/LICENCES.txt"
# its own identifier: the App Store's app, another program with drives of its own, is com.scorelessmusic.mididos, and the system keeps one app's settings for each
cat > "$APP/Contents/Info.plist" <<END
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>mididos</string>
	<key>CFBundleIdentifier</key><string>com.scorelessmusic.mididos.direct</string>
	<key>CFBundleName</key><string>mididos</string>
	<key>CFBundleDisplayName</key><string>mididos</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>$VERSION</string>
	<key>CFBundleVersion</key><string>$VERSION</string>
	<key>CFBundleIconFile</key><string>mididos</string>
	<key>LSMinimumSystemVersion</key><string>13.0</string>
	<key>LSApplicationCategoryType</key><string>public.app-category.utilities</string>
	<key>NSHighResolutionCapable</key><true/>
	<key>NSHumanReadableCopyright</key><string>Copyright © 2026 Scoreless Music. GPL-2.0-or-later.</string>
</dict>
</plist>
END

# nothing of this Mac's folders in what ships
for f in "$APP/Contents/MacOS/mididos" "$APP/Contents/Frameworks/dosbox_pure_libretro.dylib"; do
  if grep -a -q "$HOME" "$f"; then fail "$(basename "$f") contains a path under your home folder"; fi
done

if [ -n "$UNSIGNED" ]; then
  # signed by nobody, the app may only load its core with library validation off
  cp host/apple/entitlements/direct.plist "$W/adhoc.plist"
  /usr/libexec/PlistBuddy -c "Add :com.apple.security.cs.disable-library-validation bool true" "$W/adhoc.plist"
  codesign --force --sign - "$APP/Contents/Frameworks/dosbox_pure_libretro.dylib"
  codesign --force --sign - --options runtime --entitlements "$W/adhoc.plist" "$APP"
else
  codesign --force --timestamp --options runtime --sign "$IDENTITY" "$APP/Contents/Frameworks/dosbox_pure_libretro.dylib"
  codesign --force --timestamp --options runtime --entitlements host/apple/entitlements/direct.plist --sign "$IDENTITY" "$APP"
fi
codesign --verify --deep --strict "$APP" || fail "the signature does not verify"
[ "$(lipo -archs "$APP/Contents/MacOS/mididos" | wc -w)" -eq 2 ] || fail "the app is not universal"
codesign -d -v "$APP" 2>&1 | grep -q 'flags=.*runtime' || fail "the hardened runtime is not on"

if [ -n "$UNSIGNED" ]; then
  echo "Built, signed ad hoc, for this Mac only: $APP"
  exit 0
fi

codesign -d -v --verbose=4 "$APP" 2>&1 | grep -q 'Authority=Developer ID Application' || fail "not signed with the Developer ID"
ZIP="$W/notarize.zip"
ditto -c -k --keepParent "$APP" "$ZIP"
RESULT=$(xcrun notarytool submit "$ZIP" --wait --keychain-profile "$PROFILE" 2>&1) || true
echo "$RESULT"
if ! echo "$RESULT" | grep -q 'status: Accepted'; then
  ID=$(echo "$RESULT" | sed -n 's/^ *id: //p' | head -1)
  [ -z "$ID" ] || xcrun notarytool log "$ID" --keychain-profile "$PROFILE"
  fail "Apple did not accept it"
fi
xcrun stapler staple "$APP"
spctl -a -vv "$APP" 2>&1 | grep -q 'Notarized Developer ID' || fail "spctl does not say Notarized Developer ID"
rm -f "$OUT/mididos_${VERSION}_universal.app.zip"
ditto -c -k --keepParent "$APP" "$OUT/mididos_${VERSION}_universal.app.zip"
scripts/build-source.sh
if [ -z "${CI:-}${MIDIDOS_NO_INSTALL:-}" ]; then
  mkdir -p "$HOME/Applications"
  rm -rf "$HOME/Applications/mididos.app"
  ditto "$APP" "$HOME/Applications/mididos.app"
fi
echo "Release in $OUT: upload mididos_${VERSION}_universal.app.zip and mididos-$VERSION-source.tar.gz together, to the GitHub release v$VERSION: LICENCES.txt sends people there for the source."
