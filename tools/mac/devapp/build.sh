#!/bin/sh
# 맥 Dev. 앱 (JawBreaker Dev.app) — 맥에서 swiftc 로 (arm64 + x86_64 universal · ad-hoc 서명)
#   쓰는 법: tools/mac/devapp/build.sh <출력 폴더>   (lite/out/jbdev.html 이 먼저 있어야 함: python3 lite/build.py)
set -e
cd "$(dirname "$0")/../../.."
OUT=${1:-out/mac}; APP="$OUT/JawBreaker Dev.app"
[ -f lite/out/jbdev.html ] || python3 lite/build.py
VER=$(sed -n 's/^#define JDH_VERSION "\(.*\)".*/\1/p' win/version.h)
rm -rf "$APP"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
T=$(mktemp -d)
for A in arm64 x86_64; do swiftc -O -target $A-apple-macos11.0 -o "$T/dev-$A" tools/mac/devapp/main.swift; done
lipo -create -output "$APP/Contents/MacOS/JawBreaker Dev" "$T/dev-arm64" "$T/dev-x86_64"
cp lite/out/jbdev.html "$APP/Contents/Resources/jbdev.html"
# 아이콘: win/jdh.png → icns (iconutil)
I="$T/jdh.iconset"; mkdir -p "$I"
for s in 16 32 128 256 512; do sips -z $s $s win/jdh.png --out "$I/icon_${s}x${s}.png" >/dev/null; d=$((s*2)); sips -z $d $d win/jdh.png --out "$I/icon_${s}x${s}@2x.png" >/dev/null; done
iconutil -c icns "$I" -o "$APP/Contents/Resources/icon.icns"
cat > "$APP/Contents/Info.plist" <<EOP
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>JawBreaker Dev</string>
  <key>CFBundleName</key><string>JawBreaker Dev.</string>
  <key>CFBundleIdentifier</key><string>com.jawbreaker.dev</string>
  <key>CFBundleShortVersionString</key><string>$VER</string><key>CFBundleVersion</key><string>$VER</string>
  <key>CFBundlePackageType</key><string>APPL</string><key>CFBundleIconFile</key><string>icon</string>
  <key>LSMinimumSystemVersion</key><string>11.0</string><key>NSHighResolutionCapable</key><true/>
  <key>LSApplicationCategoryType</key><string>public.app-category.developer-tools</string>
</dict></plist>
EOP
codesign --force --deep -s - "$APP"
rm -rf "$T"
echo "✔ $APP"
