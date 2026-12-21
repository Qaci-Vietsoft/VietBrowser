# VietBrowser desktop image: the Linux development build in a small Linux
# desktop, shown in a web browser through noVNC. For trying VietBrowser on a
# machine without a Linux desktop (for example a Mac with Docker Desktop).
#
# Built by fork/scripts/desktop_image.py, which stages the browser files into
# the build context's vietbrowser/ folder. This is a development build: it
# must not be published as a release (platform-support spec), so the image
# goes only to a private registry repository.
#
# Run:
#   docker run --rm --shm-size 2g --security-opt seccomp=unconfined \
#     -p 127.0.0.1:6080:6080 IMAGE
# then open http://localhost:6080/vietbrowser.html. seccomp=unconfined lifts only
# Docker's own syscall filter, so that Chromium can start its sandbox, which
# then applies its own seccomp filters. Never run the browser with
# --no-sandbox.
FROM debian:bookworm-slim

ARG VIETBROWSER_VERSION
ARG CHROMIUM_VERSION
ARG VIETBROWSER_COMMIT
LABEL org.opencontainers.image.title="VietBrowser (development build)" \
      org.opencontainers.image.description="VietBrowser development build, not for release. Chromium ${CHROMIUM_VERSION}." \
      org.opencontainers.image.version="${VIETBROWSER_VERSION}" \
      org.opencontainers.image.revision="${VIETBROWSER_COMMIT}"

# Chromium's runtime libraries, fonts with Vietnamese coverage, a virtual
# display, a small window manager, and the VNC server with its web client.
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      ca-certificates dbus-x11 xdg-utils \
      libasound2 libatk-bridge2.0-0 libatk1.0-0 libatspi2.0-0 libcairo2 \
      libcups2 libdbus-1-3 libdrm2 libexpat1 libgbm1 libglib2.0-0 libgtk-3-0 \
      libnspr4 libnss3 libpango-1.0-0 libx11-6 libx11-xcb1 libxcb1 \
      libxcomposite1 libxdamage1 libxext6 libxfixes3 libxkbcommon0 \
      libxrandr2 libxshmfence1 libxss1 \
      fonts-noto-core fonts-noto-color-emoji fonts-dejavu-core \
      xvfb openbox x11vnc novnc python3-websockify tini procps \
 && rm -rf /var/lib/apt/lists/*

# ~/.config exists in the image, so that a named volume mounted there (to keep
# the profile) starts out owned by the user.
RUN useradd --create-home --uid 1000 --shell /bin/bash vietbrowser \
 && install -d -o vietbrowser -g vietbrowser /home/vietbrowser/.config
COPY --chown=root:root vietbrowser/ /opt/vietbrowser/
COPY --chown=root:root start.sh /usr/local/bin/start-vietbrowser
COPY --chown=root:root novnc-server /usr/local/bin/novnc-server
RUN chmod 0755 /usr/local/bin/start-vietbrowser /usr/local/bin/novnc-server \
      /opt/vietbrowser/vietbrowser /opt/vietbrowser/chrome_crashpad_handler

# The X server runs as the user, so it cannot create its socket folder itself.
RUN install -d -m 1777 /tmp/.X11-unix

# noVNC is served under a folder named after its version, so that files a
# browser cached from another noVNC version at the same address are never
# mixed with these. vietbrowser.html (and / and /vnc.html) lead to it.
RUN ver="novnc-$(dpkg-query -W -f '${Version}' novnc | sed 's/^[0-9]*://')" \
 && mkdir -p /opt/novnc-web \
 && ln -s /usr/share/novnc "/opt/novnc-web/$ver" \
 && target="$ver/vnc.html?autoconnect=true&amp;resize=scale&amp;reconnect=true&amp;path=websockify" \
 && printf '<!DOCTYPE html>\n<meta charset="utf-8">\n<title>VietBrowser</title>\n<meta http-equiv="refresh" content="0; url=%s">\n<a href="%s">Open VietBrowser</a>\n' \
      "$target" "$target" > /opt/novnc-web/vietbrowser.html \
 && ln -s vietbrowser.html /opt/novnc-web/index.html \
 && ln -s vietbrowser.html /opt/novnc-web/vnc.html

USER vietbrowser
WORKDIR /home/vietbrowser
# Interface language: vi (Vietnamese) by default; run with -e LANGUAGE=en
# for English. Screen size: -e SCREEN=1600x1000x24.
ENV LANGUAGE=vi LANG=C.UTF-8 SCREEN=1440x900x24 DISPLAY=:1
EXPOSE 6080
ENTRYPOINT ["/usr/bin/tini", "--", "/usr/local/bin/start-vietbrowser"]
