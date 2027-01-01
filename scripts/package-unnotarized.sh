#!/bin/bash
# 產生 dist/LivePen-<版本>-unnotarized.dmg:臨時簽署(ad-hoc),不含任何憑證資訊,也沒有公證。
set -euo pipefail
cd "$(dirname "$0")/.."
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
ADHOC=1 OUT="$WORK/dmg" scripts/build-app.sh
VERSION="$(plutil -extract CFBundleShortVersionString raw "$WORK/dmg/LivePen.app/Contents/Info.plist")"
DMG="LivePen-$VERSION-unnotarized.dmg"
ln -s /Applications "$WORK/dmg/應用程式"
mkdir -p dist
rm -f "dist/$DMG"
hdiutil create -quiet -volname "LivePen $VERSION" -srcfolder "$WORK/dmg" -fs HFS+ -format UDZO "dist/$DMG"
(cd dist && shasum -a 256 "$DMG" | tee "$DMG.sha256")
