#!/bin/bash
# Builds everything for Apple Silicon and Intel and packs it as dist/Gesture Synth 2 <version>.pkg
#
# To sign and notarise it, set these. Without them the result only opens on a Mac whose
# owner allows it by hand in System Settings.
#   APP_IDENTITY        "Developer ID Application: Your Name (TEAMID)"
#   INSTALLER_IDENTITY  "Developer ID Installer: Your Name (TEAMID)"
#   NOTARY_PROFILE      a name you gave to: xcrun notarytool store-credentials
# Set BUILD_DIR to use a folder that is already built.
set -euo pipefail
cd "$(dirname "$0")/.."

name="Gesture Synth 2"
id="com.tylerteuber.gesture-synth-2" # GS_BUNDLE_ID in CMakeLists.txt
version="$(tr -d '[:space:]' < VERSION)"
build="${BUILD_DIR:-}"
if [[ -z "$build" ]]; then
    build=build/release
    cmake -B "$build" -DCMAKE_BUILD_TYPE=Release -DGS_UNIVERSAL=ON -DGS_BUILD_TESTS=OFF
    cmake --build "$build" --config Release --parallel
fi
made="$build/src/plugin/GestureSynth2_artefacts/Release"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p dist "$work/packages"

sign() { # An identity of "-" makes an ad-hoc signature
    if [[ -n "${APP_IDENTITY:-}" ]]; then
        codesign --force --options runtime --timestamp --sign "$APP_IDENTITY" "$1"
    else
        codesign --force --sign - "$1"
    fi
    codesign --verify --strict "$1"
}

# pack <key> <bundle> <folder it goes in>
pack() {
    local root="$work/$1"
    mkdir -p "$root"
    ditto "$2" "$root/$(basename "$2")"
    xattr -cr "$root"
    mkdir -p "$root/$(basename "$2")/Contents/Resources"
    cp THIRD-PARTY.md "$root/$(basename "$2")/Contents/Resources/"
    sign "$root/$(basename "$2")"
    # Otherwise the installer would follow copies the user has moved elsewhere.
    pkgbuild --analyze --root "$root" "$work/$1.plist" > /dev/null
    plutil -replace 0.BundleIsRelocatable -bool NO "$work/$1.plist"
    pkgbuild --root "$root" --component-plist "$work/$1.plist" --identifier "$id.$1" --version "$version" \
        --install-location "$3" "$work/packages/$1.pkg" > /dev/null
}
pack app  "$made/Standalone/$name.app"  /Applications
pack au   "$made/AU/$name.component"    /Library/Audio/Plug-Ins/Components
pack vst3 "$made/VST3/$name.vst3"       /Library/Audio/Plug-Ins/VST3
pack clap "$made/CLAP/$name.clap"       /Library/Audio/Plug-Ins/CLAP

{
    echo '<?xml version="1.0" encoding="utf-8"?><installer-gui-script minSpecVersion="2">'
    echo "<title>$name</title><options customize=\"allow\" require-scripts=\"false\" hostArchitectures=\"arm64,x86_64\"/>"
    echo '<volume-check><allowed-os-versions><os-version min="12.0"/></allowed-os-versions></volume-check>'
    echo '<choices-outline><line choice="au"/><line choice="vst3"/><line choice="clap"/><line choice="app"/></choices-outline>'
    for each in "au:Audio Unit:for Logic and GarageBand" "vst3:VST3:for most other DAWs" "clap:CLAP:for Bitwig, Reaper and others" "app:App:to play without a DAW"; do
        IFS=: read -r key title about <<< "$each"
        echo "<choice id=\"$key\" title=\"$title\" description=\"$about\"><pkg-ref id=\"$id.$key\"/></choice>"
        echo "<pkg-ref id=\"$id.$key\" version=\"$version\">$key.pkg</pkg-ref>"
    done
    echo '</installer-gui-script>'
} > "$work/distribution.xml"

out="dist/$name $version.pkg"
productbuild --distribution "$work/distribution.xml" --package-path "$work/packages" \
    ${INSTALLER_IDENTITY:+--sign "$INSTALLER_IDENTITY"} "$out" > /dev/null

if [[ -n "${NOTARY_PROFILE:-}" ]]; then
    xcrun notarytool submit "$out" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$out"
fi
echo "Made $out"
