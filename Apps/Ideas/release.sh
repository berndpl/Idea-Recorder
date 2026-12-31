#!/bin/sh
# Makes the download of Ideas for the Mac: Apps/Ideas/dist/Ideas-mac.zip. Publishes nothing. See Device/Firmware/docs/RELEASE.md.
#
#   Apps/Ideas/release.sh             signed, notarized by Apple, with Apple's ticket attached
#   Apps/Ideas/release.sh unsigned    the same build without an Apple account, to try the steps; not for others
#
# Signing needs the Developer ID of the team in the project, and once: xcrun notarytool store-credentials ideas
# Another name than "ideas": NOTARY_PROFILE=name Apps/Ideas/release.sh
set -eu
mode=${1:-signed}
[ "$mode" = signed ] || [ "$mode" = unsigned ] || { echo "Usage: Apps/Ideas/release.sh [unsigned]"; exit 2; }
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
[ -z "$(git status --porcelain -- Apps/Ideas LICENSE)" ] || { echo "Apps/Ideas has changes that are not committed. Commit them first."; exit 1; }

# Built from the committed files in a neutral folder. A build in the project folder puts the owner's home folder into the app.
work=$(mktemp -d /tmp/ideas-release-XXXXXX)
trap 'rm -rf "$work"' EXIT
git archive HEAD Apps/Ideas LICENSE | tar -x -C "$work"
mkdir "$work/Ideas"

# "archive", not "build": an archive leaves out the debug information, which names every folder of the build.
build() {
  xcodebuild -quiet archive -project "$work/Apps/Ideas/Ideas.xcodeproj" -scheme Ideas -configuration Release \
    -destination "generic/platform=macOS" -derivedDataPath "$work/derived" -archivePath "$work/Ideas.xcarchive" "$@"
}
# No extended attributes: as "._" files they would lie inside the app when another program than the Finder unpacks it.
pack() { ditto -c -k --norsrc --noextattr --noqtn --noacl --keepParent "$1" "$2"; }

if [ "$mode" = unsigned ]; then
  build CODE_SIGNING_ALLOWED=NO
  mv "$work/Ideas.xcarchive/Products/Applications/Ideas.app" "$work/Ideas/"
  out=Apps/Ideas/dist/Ideas-mac-UNSIGNED.zip
else
  build -allowProvisioningUpdates
  cat > "$work/export.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>method</key><string>developer-id</string><key>signingStyle</key><string>automatic</string></dict></plist>
PLIST
  xcodebuild -quiet -exportArchive -archivePath "$work/Ideas.xcarchive" -exportOptionsPlist "$work/export.plist" -exportPath "$work/Ideas" -allowProvisioningUpdates
  find "$work/Ideas" -mindepth 1 -maxdepth 1 ! -name Ideas.app -exec rm -rf {} +
  pack "$work/Ideas/Ideas.app" "$work/to-apple.zip"
  xcrun notarytool submit "$work/to-apple.zip" --keychain-profile "${NOTARY_PROFILE:-ideas}" --wait
  xcrun stapler staple "$work/Ideas/Ideas.app"        # fails if Apple said no
  codesign --verify --deep --strict "$work/Ideas/Ideas.app"
  spctl --assess --type execute "$work/Ideas/Ideas.app"
  out=Apps/Ideas/dist/Ideas-mac.zip
fi

cp LICENSE "$work/Ideas/LICENSE.txt"
mkdir -p Apps/Ideas/dist
rm -f "$out"
pack "$work/Ideas" "$out"
python3 -B Device/Firmware/tools/download.py look "$out" || { rm -f "$out"; echo "NOT READY: the download was deleted."; exit 1; }
shasum -a 256 "$out"
echo "Ready, not published. Next: Device/Firmware/docs/RELEASE.md"
