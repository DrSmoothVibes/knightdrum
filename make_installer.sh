#!/bin/bash
# KnightDrum — build (universal AU + VST3), sign, validate and package for macOS.
# Usage:  cd ~/Desktop/KnightDrum && chmod +x make_installer.sh && ./make_installer.sh
set -e
cd "$(dirname "$0")"
NAME="KnightDrum"
VERSION="1.0.0"
OUT="$(pwd)/installer"
BUILD="$(pwd)/build"

echo "==> $NAME $VERSION — building universal AU + VST3 (macOS 11+)"
command -v cmake >/dev/null || { echo "cmake not found (install it with: brew install cmake)"; exit 1; }

JUCE_ARG=""
for d in "$(pwd)/JUCE" "$HOME/Desktop/JUCE" "$HOME/JUCE"; do
  if [ -f "$d/CMakeLists.txt" ]; then JUCE_ARG="-DJUCE_DIR=$d"; echo "    using JUCE at $d"; break; fi
done
[ -z "$JUCE_ARG" ] && echo "    no local JUCE found — fetching JUCE 8.0.4 (first build only)"

cmake -B "$BUILD" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 $JUCE_ARG > "$BUILD.log" 2>&1 || { tail -30 "$BUILD.log"; exit 1; }
cmake --build "$BUILD" --config Release -j"$(sysctl -n hw.ncpu)" >> "$BUILD.log" 2>&1 || { tail -40 "$BUILD.log"; exit 1; }

AU="$BUILD/${NAME}_artefacts/Release/AU/$NAME.component"
VST3="$BUILD/${NAME}_artefacts/Release/VST3/$NAME.vst3"
[ -d "$AU" ] && [ -d "$VST3" ] || { echo "Build products missing"; exit 1; }
echo "==> Built: $(lipo -archs "$AU/Contents/MacOS/$NAME")"

# ---- code signing (Developer ID if available, otherwise ad-hoc)
APP_ID=$(security find-identity -v -p codesigning 2>/dev/null | grep "Developer ID Application" | head -1 | sed -E 's/.*"(.*)"/\1/')
INST_ID=$(security find-identity -v 2>/dev/null | grep "Developer ID Installer" | head -1 | sed -E 's/.*"(.*)"/\1/')
for b in "$AU" "$VST3"; do
  if [ -n "$APP_ID" ]; then codesign --force --deep --options runtime --timestamp --sign "$APP_ID" "$b"
  else codesign --force --deep --sign - "$b"; fi
done
echo "==> Signed with: ${APP_ID:-ad-hoc}"

# ---- validate the AU (temporarily placed so auval can see it, then put back exactly as it was:
#      nothing is left installed - you install KnightDrum yourself from the .pkg)
# Old test copies in your user Plug-Ins folder (from earlier builds) would hide the version you install from the
# .pkg, so they are removed. The new build is placed there only while auval checks it, then removed again.
UC="$HOME/Library/Audio/Plug-Ins/Components/$NAME.component"
UV="$HOME/Library/Audio/Plug-Ins/VST3/$NAME.vst3"
[ -e "$UC" ] || [ -e "$UV" ] && echo "==> Removing old test copies of $NAME from ~/Library/Audio/Plug-Ins"
rm -rf "$UC" "$UV"
mkdir -p "$HOME/Library/Audio/Plug-Ins/Components"
cp -R "$AU" "$HOME/Library/Audio/Plug-Ins/Components/"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
sleep 2
if auval -v aumu KdrM Ksnr > "$BUILD/auval.log" 2>&1; then echo "==> auval: PASS"; else echo "==> auval: FAILED (see build/auval.log)"; tail -20 "$BUILD/auval.log"; fi
rm -rf "$UC"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true

# ---- installer package
rm -rf "$OUT"; mkdir -p "$OUT/root_au/Library/Audio/Plug-Ins/Components" "$OUT/root_vst3/Library/Audio/Plug-Ins/VST3"
cp -R "$AU" "$OUT/root_au/Library/Audio/Plug-Ins/Components/"
cp -R "$VST3" "$OUT/root_vst3/Library/Audio/Plug-Ins/VST3/"
pkgbuild --root "$OUT/root_au" --identifier com.knightsnare.knightdrum.au --version "$VERSION" --install-location / "$OUT/au.pkg" >/dev/null
pkgbuild --root "$OUT/root_vst3" --identifier com.knightsnare.knightdrum.vst3 --version "$VERSION" --install-location / "$OUT/vst3.pkg" >/dev/null
PKG="$OUT/${NAME}_${VERSION}_Installer.pkg"
if [ -n "$INST_ID" ]; then
  productbuild --package "$OUT/au.pkg" --package "$OUT/vst3.pkg" --sign "$INST_ID" "$PKG" >/dev/null
else
  productbuild --package "$OUT/au.pkg" --package "$OUT/vst3.pkg" "$PKG" >/dev/null
fi
rm -rf "$OUT/root_au" "$OUT/root_vst3" "$OUT/au.pkg" "$OUT/vst3.pkg"

set +e   # from here on every step is checked explicitly
# ---- no Developer ID: a self-build. The plugins are ad-hoc signed and work on this Mac.
if [ -z "$INST_ID" ] || [ -z "$APP_ID" ]; then
  echo ""
  echo "DONE (self-build, not notarised)"
  echo "  Installer: $PKG"
  echo "  No Developer ID certificate was found, so the installer is not notarised. It installs fine on this Mac;"
  echo "  on another Mac, macOS will ask you to allow it in System Settings > Privacy & Security."
  exit 0
fi
# ---- notarise with Apple. The login is read from a notarytool keychain profile on this Mac (never from this
#      repository): NOTARY_PROFILE if set, otherwise a profile called "knightsnare".
AUTH=()
try_profile() { xcrun notarytool history --keychain-profile "$1" >/dev/null 2>&1 && AUTH=(--keychain-profile "$1"); }
try_profile "${NOTARY_PROFILE:-knightsnare}" || true
if [ ${#AUTH[@]} -eq 0 ]; then
  TEAM_ID=$(echo "$APP_ID" | sed -E 's/.*\(([A-Z0-9]{10})\).*/\1/')
  P="${NOTARY_PROFILE:-knightsnare}"
  echo ""
  echo "==> One-time setup: save your notarisation login in the keychain (profile '$P')"
  echo "    Apple ID email + an app-specific password from appleid.apple.com"
  xcrun notarytool store-credentials "$P" --team-id "$TEAM_ID" || { echo "!! Could not save credentials"; exit 1; }
  AUTH=(--keychain-profile "$P")
fi
echo "==> Notarising with Apple — usually 1-5 minutes…"
xcrun notarytool submit "$PKG" "${AUTH[@]}" --wait > "$BUILD/notary.log" 2>&1 || true
if grep -q "status: Accepted" "$BUILD/notary.log"; then
  xcrun stapler staple "$PKG" >/dev/null && echo "==> Notarised and stapled"
else
  echo "!! Notarisation failed:"; tail -15 "$BUILD/notary.log"
  SUB=$(grep -m1 "id:" "$BUILD/notary.log" | awk '{print $2}')
  [ -n "$SUB" ] && xcrun notarytool log "$SUB" "${AUTH[@]}" | tail -30
  exit 1
fi
spctl --assess --type install -vv "$PKG" 2>&1 | grep -E "accepted|source=" | sed 's/^/    /'

# ---- Gumroad upload: one zip on your Desktop; unzipping it gives a folder with the installer inside
rm -rf "$(pwd)/gumroad"
STAGE="$(mktemp -d)/${NAME}_${VERSION}_Mac"; mkdir -p "$STAGE"
cp "$PKG" "$STAGE/"
ZIP="$HOME/Desktop/${NAME}_${VERSION}_Mac.zip"
rm -f "$ZIP"
ditto -c -k --keepParent "$STAGE" "$ZIP"
rm -rf "$(dirname "$STAGE")"
echo "==> Gumroad file: $ZIP"

echo ""
echo "DONE"
echo "  Upload to Gumroad:  $ZIP   (unzips to ${NAME}_${VERSION}_Mac/${NAME}_${VERSION}_Installer.pkg)"
echo "  Install yourself:   $PKG"
echo "Double-click the .pkg to install KnightDrum (AU + VST3), then quit and reopen your DAW."
