#!/bin/sh
# Starts the virtual display, the window manager, the VNC server (reachable
# only inside the container), noVNC on port 6080, and VietBrowser. The browser
# is started again if its window is closed.
set -eu

mkdir -p /tmp/fb
Xvfb "$DISPLAY" -screen 0 "$SCREEN" -nolisten tcp -fbdir /tmp/fb &
for _ in $(seq 50); do [ -e /tmp/.X11-unix/X1 ] && break; sleep 0.1; done

eval "$(dbus-launch --sh-syntax)"
openbox >/tmp/openbox.log 2>&1 &
x11vnc -display "$DISPLAY" -localhost -forever -shared -nopw -quiet \
  -rfbport 5900 >/tmp/x11vnc.log 2>&1 &
novnc-server --web /opt/novnc-web 6080 localhost:5900 >/tmp/novnc.log 2>&1 &

# Chromium needs a large /dev/shm; with Docker's default 64 MB it would
# crash tabs, so fall back to /tmp when --shm-size was not given.
shm_flag=""
if [ "$(df -k /dev/shm | awk 'NR==2 {print $2}')" -lt 1000000 ]; then
  echo "note: /dev/shm is small (run with --shm-size 2g); using /tmp instead"
  shm_flag="--disable-dev-shm-usage"
fi

echo "VietBrowser $(cat /opt/vietbrowser/VERSION 2>/dev/null): open http://localhost:6080/vietbrowser.html"
while true; do
  /opt/vietbrowser/vietbrowser --password-store=basic --start-maximized \
    $shm_flag "$@" >>/tmp/vietbrowser.log 2>&1 || true
  sleep 1
done
