#!/bin/sh
# Installs FM-1 Native's VST3 and AU for this user and clears macOS's download flag on them.
cd "$(dirname "$0")" || exit 1
V="$HOME/Library/Audio/Plug-Ins/VST3"; C="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$V" "$C"
rm -rf "$V/FM-1 Native.vst3" "$C/FM-1 Native.component"
cp -R "FM-1 Native.vst3" "$V/" && cp -R "FM-1 Native.component" "$C/" || { echo "Copy failed."; exit 1; }
xattr -dr com.apple.quarantine "$V/FM-1 Native.vst3" "$C/FM-1 Native.component" 2>/dev/null
[ -d "FM-1 Native.app" ] && xattr -dr com.apple.quarantine "FM-1 Native.app" 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo "FM-1 Native is installed. Rescan plug-ins in Ableton Live (Settings > Plug-Ins)."
