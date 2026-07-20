#!/bin/sh
# Package the built binary into a self-contained double-clickable macOS .app.
# The game is fully procedural (no external assets), and raylib is statically
# linked, so the bundle is a single standalone executable.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$ROOT/dist/MilitaryStrategy.app"
BIN="$ROOT/build/military_strategy"

[ -f "$BIN" ] || { echo "build first: make"; exit 1; }

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS"
cp "$BIN" "$APP/Contents/MacOS/MilitaryStrategy"
chmod +x "$APP/Contents/MacOS/MilitaryStrategy"

cat > "$APP/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key>            <string>Military Strategy</string>
  <key>CFBundleDisplayName</key>     <string>Military Strategy</string>
  <key>CFBundleExecutable</key>      <string>MilitaryStrategy</string>
  <key>CFBundleIdentifier</key>      <string>com.local.militarystrategy</string>
  <key>CFBundleVersion</key>         <string>2.0</string>
  <key>CFBundleShortVersionString</key><string>2.0</string>
  <key>CFBundlePackageType</key>     <string>APPL</string>
  <key>LSMinimumSystemVersion</key>  <string>10.13</string>
  <key>NSHighResolutionCapable</key> <true/>
  <key>NSPrincipalClass</key>        <string>NSApplication</string>
</dict>
</plist>
PLIST

echo "packaged $APP"
