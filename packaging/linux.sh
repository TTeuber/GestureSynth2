#!/bin/bash
# Builds everything and packs it as dist/gesture-synth-2-<version>-linux-<cpu>.tar.gz
# Set BUILD_DIR to use a folder that is already built.
set -euo pipefail
cd "$(dirname "$0")/.."

name="Gesture Synth 2"
build="${BUILD_DIR:-}"
if [[ -z "$build" ]]; then
    build=build/release
    cmake -B "$build" -DCMAKE_BUILD_TYPE=Release -DGS_BUILD_TESTS=OFF
    cmake --build "$build" --parallel
fi
made="$build/src/plugin/GestureSynth2_artefacts/Release"
folder="gesture-synth-2-$(tr -d '[:space:]' < VERSION)-linux-$(uname -m)"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p dist "$work/$folder"
cp -R "$made/VST3/$name.vst3" "$made/CLAP/$name.clap" "$made/Standalone/$name" THIRD-PARTY.md "$work/$folder/"
cat > "$work/$folder/install.sh" <<'INSTALL'
#!/bin/sh
# Copies the plugins and the app into your home folder. Nothing needs root.
set -e
cd "$(dirname "$0")"
mkdir -p ~/.vst3 ~/.clap ~/.local/bin
rm -rf ~/.vst3/"Gesture Synth 2.vst3"
cp -R "Gesture Synth 2.vst3" ~/.vst3/
cp "Gesture Synth 2.clap" ~/.clap/
cp "Gesture Synth 2" ~/.local/bin/gesture-synth-2
echo "Installed. The app is ~/.local/bin/gesture-synth-2"
if ! ldconfig -p 2>/dev/null | grep -q libwebkit2gtk-4; then
    echo "Its window needs WebKitGTK. On Debian and Ubuntu: sudo apt install libwebkit2gtk-4.1-0"
fi
INSTALL
chmod +x "$work/$folder/install.sh"
tar -czf "dist/$folder.tar.gz" -C "$work" "$folder"
echo "Made dist/$folder.tar.gz"
