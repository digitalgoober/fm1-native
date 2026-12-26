#!/bin/sh
# Installs FM-1 Native for this user: the VST3 in ~/.vst3, the app in ~/.local/share/fm1-native
set -e
cd "$(dirname "$0")"
mkdir -p "$HOME/.vst3" "$HOME/.local/share/fm1-native" "$HOME/.local/bin" "$HOME/.local/share/applications"
rm -rf "$HOME/.vst3/FM-1 Native.vst3"
cp -R "FM-1 Native.vst3" "$HOME/.vst3/"
cp "FM-1 Native App/FM-1 Native" "FM-1 Native App/libfm1emu.so" "FM-1 Native App/fm1-native.png" "$HOME/.local/share/fm1-native/"
chmod +x "$HOME/.local/share/fm1-native/FM-1 Native"
ln -sf "$HOME/.local/share/fm1-native/FM-1 Native" "$HOME/.local/bin/fm1-native"
cat > "$HOME/.local/share/applications/fm1-native.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=FM-1 Native
Comment=FM-1 firmwares, two at a time, with a 4-track tape recorder
Exec="$HOME/.local/share/fm1-native/FM-1 Native"
Icon=$HOME/.local/share/fm1-native/fm1-native.png
Categories=Audio;AudioVideo;Music;
Terminal=false
DESK
echo "Installed. The plugin is in ~/.vst3; start the app from your menu or run fm1-native."
