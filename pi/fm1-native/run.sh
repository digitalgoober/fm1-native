#!/bin/sh
# FM-1 Native on the Raspberry Pi 400 (ayvatOS). Like VMPC2000XL it runs on its own small X display
# that exists only while it is open. Quit with Ctrl+Q (or close the window) to come back to the launcher.
HERE="$(cd "$(dirname "$0")" && pwd)"
E=/usr/lib/ayvat-extra
# its firmwares, saves, settings and tapes live on the ROMS partition, so they survive updates and can
# be copied on and off from a computer: /roms/fm1-native
DATA=/roms/fm1-native
U="$(awk -F: -v u="$(id -u)" '$3 == u { print $6 }' /etc/passwd)"; [ -n "$U" ] || U="${HOME:-/root}"
link () {  # link "$1" (in the home folder) to "$2" (on ROMS), moving anything already there
    mkdir -p "$2" "$(dirname "$1")"
    if [ -d "$1" ] && [ ! -L "$1" ]; then cp -r "$1/." "$2/" 2>/dev/null && rm -rf "$1"; fi
    [ -L "$1" ] || ln -s "$2" "$1"
}
if mkdir -p "$DATA" 2>/dev/null; then
    link "$U/.config/FM-1 Native" "$DATA/settings"
    link "$U/Music/FM-1 Native" "$DATA"
    LOG="$DATA/last-run.log"
else
    LOG=/tmp/fm1-native-last-run.log
fi
command -v mpc >/dev/null 2>&1 && mpc -q pause 2>/dev/null
exec "$E/bin/xinit" "$HERE/session.sh" -- "$E/xorg/Xorg" :7 vt7 -keeptty -nolisten tcp -noreset -novtswitch \
    -config "$HERE/xorg.conf" -modulepath "$E/xorg/modules" -logfile /tmp/fm1-native-xorg.log >"$LOG" 2>&1
