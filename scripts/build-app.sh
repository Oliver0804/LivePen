#!/bin/bash
# 產生通用版(Apple 晶片 + Intel)dist/LivePen.app 並簽署。公開發布請用 scripts/release.sh
# ADHOC=1 時不使用任何憑證(公開下載的未公證版用這個);OUT 可指定輸出資料夾
# TIMESTAMP=1 時加上公證所需的安全時間戳(需連線到 Apple)
set -euo pipefail
cd "$(dirname "$0")/.."

ARCHS=(--arch arm64 --arch x86_64)
swift build -c release "${ARCHS[@]}" --product LivePen
swift build -c release "${ARCHS[@]}" --product LivePenLab
BIN="$(swift build -c release "${ARCHS[@]}" --show-bin-path)"
APP="${OUT:-dist}/LivePen.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BIN/LivePen" "$APP/Contents/MacOS/"
strip -S -x "$APP/Contents/MacOS/LivePen" 2>/dev/null # 除錯資訊含編譯者的本機路徑
cp Resources/Info.plist "$APP/Contents/"

ICONSET="$(mktemp -d)/LivePen.iconset"
mkdir "$ICONSET"
"$BIN/LivePenLab" icon "$ICONSET/base.png" >/dev/null
for s in 16 32 128 256 512; do
  sips -z $s $s "$ICONSET/base.png" --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
  sips -z $((s*2)) $((s*2)) "$ICONSET/base.png" --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
rm "$ICONSET/base.png"
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/LivePen.icns"
rm -rf "$(dirname "$ICONSET")"

# 優先用 Developer ID(效期長、更新後系統仍認得是同一個 App,不必重新授權);只用雜湊值,不印出名稱
pick() { security find-identity -v -p codesigning | awk -v k="$1" 'index($0, k) { print $2; exit }'; }
ID="$(pick 'Developer ID Application')"; KIND="Developer ID"
[ -n "$ID" ] || { ID="$(pick 'Apple Development')"; KIND="Apple Development"; }
[ -z "${ADHOC:-}" ] || ID=""
[ -n "$ID" ] || { ID="-"; KIND="臨時簽署(每次更新都要重新授權)"; }
STAMP=--timestamp=none; [ -z "${TIMESTAMP:-}" ] || STAMP=--timestamp
codesign --force --options runtime "$STAMP" --entitlements Resources/LivePen.entitlements --sign "$ID" "$APP"
codesign --verify --strict "$APP"
echo "完成:$APP(簽署:$KIND)"
