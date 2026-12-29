#!/bin/sh
# Inside FM-1 Native's X display
HERE="$(cd "$(dirname "$0")" && pwd)"
E=/usr/lib/ayvat-extra
export XDG_CONFIG_HOME="$HOME/.config" XDG_DATA_HOME="$HOME/.local/share" XDG_CACHE_HOME="$HOME/.cache"
"$E/bin/xsetroot" -solid "#101014" 2>/dev/null
"$E/bin/xset" s off -dpms 2>/dev/null
"$E/bin/matchbox-window-manager" -use_titlebar no -use_cursor yes &
export FM1_FULLSCREEN=1                       # the whole screen, no window frame
# X11 libraries live in ayvat-extra; lib/ has anything the image lacks
export LD_LIBRARY_PATH="$HERE/lib:$E${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$HERE/FM-1 Native"
