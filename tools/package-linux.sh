#!/bin/sh
# Builds and packages FM-1 Native for Linux x64 on this machine (the same layout as the plugin-linux
# workflow): dist/FM-1-Native-Linux-x64.tar.gz with the VST3, the app, the emulator engine and the installer.
set -e
cd "$(dirname "$0")/.."
cargo build --release --manifest-path emu/Cargo.toml
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release ${JUCE_DIR:+-DJUCE_DIR="$JUCE_DIR"} >/dev/null
cmake --build build --target FM1Native_VST3 FM1Native_Standalone -j"$(nproc)"
A=build/FM1Native_artefacts/Release
D="dist/FM-1 Native"
rm -rf dist && mkdir -p "$D/FM-1 Native App"
cp -R "$A/VST3/FM-1 Native.vst3" "$D/"
mkdir -p "$D/FM-1 Native.vst3/Contents/Resources"
cp emu/target/release/libfm1emu.so "$D/FM-1 Native.vst3/Contents/Resources/"
cp "$A/Standalone/FM-1 Native" emu/target/release/libfm1emu.so "$D/FM-1 Native App/"
cp Source/Resources/icon-square.png "$D/FM-1 Native App/fm1-native.png"
strip "$D/FM-1 Native App/FM-1 Native" "$D/FM-1 Native.vst3/Contents/x86_64-linux/"*.so || true
cp INSTALL-LINUX.md "$D/INSTALL.md"
cp install-linux.sh "$D/"
chmod +x "$D/install-linux.sh" "$D/FM-1 Native App/FM-1 Native"
(cd dist && tar czf FM-1-Native-Linux-x64.tar.gz "FM-1 Native")
echo "dist/FM-1-Native-Linux-x64.tar.gz"
