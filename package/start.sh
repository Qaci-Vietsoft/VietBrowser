#!/bin/sh
export XDG_RUNTIME_DIR=$(mktemp -d) DISPLAY=:77
Xvfb :77 -screen 0 1600x1000x24 -nolisten tcp 2>/dev/null & sleep 1
openbox 2>/dev/null &
x11vnc -display :77 -forever -shared -localhost -rfbport 5900 -passwd "${VNC_PASSWORD:-vietbrowser}" -quiet 2>/dev/null &
websockify --web /usr/share/novnc 6080 localhost:5900 2>/dev/null &
exec /opt/vietbrowser/vietbrowser
