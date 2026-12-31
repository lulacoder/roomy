#!/bin/sh
# Builds Roomy.app next to this script.
set -e
cd "$(dirname "$0")"
PATH="$HOME/.blood/bin:$PATH"
app=Roomy.app/Contents
# The oldest macOS the app opens on. Blood would pick 15, and ignores anything below 14.4.
# Keep LSMinimumSystemVersion below the same.
export MACOSX_DEPLOYMENT_TARGET=14.4
mkdir -p "$app/MacOS" "$app/Resources"
cp icon/roomy.icns "$app/Resources/"
blood build roomy.main --release -o "$app/MacOS/roomy"
cat > "$app/Info.plist" <<'P'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Roomy</string>
  <key>CFBundleIdentifier</key><string>local.roomy</string>
  <key>CFBundleIconFile</key><string>roomy</string>
  <key>CFBundleExecutable</key><string>roomy</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.4</string>
  <key>LSMinimumSystemVersion</key><string>14.4</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSDesktopFolderUsageDescription</key><string>Roomy reads file names and sizes to show what is using space.</string>
  <key>NSDocumentsFolderUsageDescription</key><string>Roomy reads file names and sizes to show what is using space.</string>
  <key>NSDownloadsFolderUsageDescription</key><string>Roomy reads file names and sizes to show what is using space.</string>
</dict></plist>
P
codesign --force --sign - Roomy.app
echo "Built $(pwd)/Roomy.app"
