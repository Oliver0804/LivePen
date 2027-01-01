#!/bin/bash
# 產生已公證的 dist/LivePen-<版本>.dmg。只做檔案,不會公開或上傳到 Apple 公證以外的地方。
# 注意:簽署會讓下載者看到憑證上的名稱與 Team ID。不想露出請改用 scripts/package-unnotarized.sh。
# 用法:ASC_ENV=<含 ASC_KEY_ID / ASC_ISSUER_ID / ASC_KEY_PATH 的檔案> scripts/release.sh
set -euo pipefail
cd "$(dirname "$0")/.."
. "${ASC_ENV:?請用 ASC_ENV 指定 App Store Connect API key 設定檔(放在 repo 外)}"
KEY="${ASC_KEY_PATH/#\~/$HOME}"

TIMESTAMP=1 scripts/build-app.sh
APP=dist/LivePen.app
ID="$(security find-identity -v -p codesigning | awk 'index($0, "Developer ID Application") { print $2; exit }')"
[ -n "$ID" ] || { echo "找不到 Developer ID 憑證,無法公證"; exit 1; }
VERSION="$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")"
DMG="dist/LivePen-$VERSION.dmg"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

notarize() { # 只印狀態,不印帳號識別碼
  local out status id
  out="$(xcrun notarytool submit "$1" --key "$KEY" --key-id "$ASC_KEY_ID" --issuer "$ASC_ISSUER_ID" --wait --timeout 30m --output-format json)"
  status="$(plutil -extract status raw - <<<"$out")"
  echo "公證 $(basename "$1"):$status"
  [ "$status" = Accepted ] && return
  id="$(plutil -extract id raw - <<<"$out")"
  xcrun notarytool log "$id" --key "$KEY" --key-id "$ASC_KEY_ID" --issuer "$ASC_ISSUER_ID" | grep -E '"(message|path|severity)"'
  exit 1
}

# 先公證並釘選 App 本身,離線第一次打開也能通過;再處理 DMG
ditto -c -k --keepParent "$APP" "$WORK/LivePen.zip"
notarize "$WORK/LivePen.zip"
xcrun stapler staple -q "$APP"

mkdir "$WORK/dmg"
ditto "$APP" "$WORK/dmg/LivePen.app"
ln -s /Applications "$WORK/dmg/應用程式"
rm -f "$DMG"
hdiutil create -quiet -volname "LivePen $VERSION" -srcfolder "$WORK/dmg" -fs HFS+ -format UDZO "$DMG"
codesign --force --timestamp --sign "$ID" "$DMG"
notarize "$DMG"
xcrun stapler staple -q "$DMG"
(cd dist && shasum -a 256 "$(basename "$DMG")" | tee "$(basename "$DMG").sha256")
