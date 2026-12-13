# VietBrowser Chromium build environment (design D7, task 1.1).
#
# Ubuntu 22.04 with Chromium's build dependencies installed as root when the
# image is built, and depot_tools at a pinned commit. Commands run as the
# unprivileged user "builder", whose UID and GID match the host user, with the
# Chromium checkout mounted at /chromium. Use fork/scripts/build_env.py rather
# than calling docker directly:
#
#   fork/scripts/build_env.py image          # build this image
#   fork/scripts/build_env.py run -- gn --version
#
# Pins (update together, see docs/development/fork-maintenance.md once written):
#   - the base image digest below;
#   - CHROMIUM_DEPS_TAG and INSTALL_BUILD_DEPS_SHA256: the Chromium tag whose
#     build/install-build-deps.py installs the system packages, and that file's
#     SHA-256. It may lag the pinned Chromium version; it changes rarely.
#   - DEPOT_TOOLS_COMMIT: depot_tools is checked out at this commit and its
#     self-update is turned off (DEPOT_TOOLS_UPDATE=0). Its bootstrap (CIPD
#     client, Python) is verified by depot_tools against its own digest files.

FROM ubuntu:22.04@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb

ARG DEBIAN_FRONTEND=noninteractive
ARG CHROMIUM_DEPS_TAG=156.0.8078.149
ARG INSTALL_BUILD_DEPS_SHA256=7a24b2a9d6085f877fea87dd4d3d0bd9236b3ca3c2d07992af81ca7fdad25624
ARG DEPOT_TOOLS_COMMIT=a3d64b95060cc249bf65843c0fc9693a0f267bf5
ARG BUILDER_UID=1000
ARG BUILDER_GID=1000

# Tools the dependency script and depot_tools need before anything else.
# install-build-deps.py calls sudo even when run as root, so sudo is installed
# for the root steps only; the builder user gets no sudo rights.
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      bzip2 ca-certificates curl file git locales lsb-release procps python3 \
      sudo time tzdata xz-utils zstd \
 && rm -rf /var/lib/apt/lists/*

# Chromium's own list of build dependencies, fetched from the pinned tag and
# checked against its SHA-256 before it runs.
RUN curl -fsSL "https://chromium.googlesource.com/chromium/src/+/refs/tags/${CHROMIUM_DEPS_TAG}/build/install-build-deps.py?format=TEXT" \
      | base64 -d > /tmp/install-build-deps.py \
 && echo "${INSTALL_BUILD_DEPS_SHA256}  /tmp/install-build-deps.py" | sha256sum -c - \
 && apt-get update \
 && python3 /tmp/install-build-deps.py --no-prompt --no-syms --no-arm \
      --no-chromeos-fonts --no-backwards-compatible \
 && rm -rf /var/lib/apt/lists/* /tmp/install-build-deps.py

RUN sed -i 's/^# *\(en_US.UTF-8\)/\1/; s/^# *\(vi_VN\)/\1/' /etc/locale.gen && locale-gen
ENV LANG=en_US.UTF-8

RUN groupadd --gid "${BUILDER_GID}" builder \
 && useradd --create-home --uid "${BUILDER_UID}" --gid "${BUILDER_GID}" --shell /bin/bash builder

# depot_tools at the pinned commit; the commit check fails the build on mismatch.
RUN git clone --quiet https://chromium.googlesource.com/chromium/tools/depot_tools.git /opt/depot_tools \
 && git -C /opt/depot_tools checkout --quiet "${DEPOT_TOOLS_COMMIT}" \
 && test "$(git -C /opt/depot_tools rev-parse HEAD)" = "${DEPOT_TOOLS_COMMIT}" \
 && chown -R builder:builder /opt/depot_tools

# Traffic test (design D7, task 3.5): tcpdump records DNS and TLS SNI while the
# browser runs. File capabilities let the unprivileged builder user capture,
# but only when the container is started with --cap-add NET_RAW and NET_ADMIN.
RUN apt-get update \
 && apt-get install -y --no-install-recommends tcpdump libcap2-bin \
 && rm -rf /var/lib/apt/lists/* \
 && setcap cap_net_raw,cap_net_admin=eip /usr/bin/tcpdump

# Vietnamese input test (fork/scripts/input_test.py, establish-chromium-fork
# task 4.5): IBus with the Unikey engine (Telex) and IBus's GTK 3 input module,
# which the browser loads; a window manager, so that the browser's window is
# active; xdotool, which types real X11 key events.
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      dbus-x11 ibus ibus-gtk3 ibus-unikey openbox xdotool \
 && rm -rf /var/lib/apt/lists/*

# Windows cross builds (establish-chromium-fork task 7.1, docs/win_cross.md):
# Chromium keeps the Windows SDK in a case-insensitive folder made with
# ciopfs, a FUSE file system, which needs fusermount. Only containers started
# with build_env.py run --fuse can use it.
RUN apt-get update \
 && apt-get install -y --no-install-recommends fuse \
 && rm -rf /var/lib/apt/lists/*

USER builder
# No self-update (keeps the pin) and no usage metrics sent by depot_tools.
ENV PATH=/opt/depot_tools:$PATH \
    DEPOT_TOOLS_UPDATE=0 \
    DEPOT_TOOLS_METRICS=0 \
    DEPOT_TOOLS_COLLECT_METRICS=0

# Bootstrap depot_tools once, here, since DEPOT_TOOLS_UPDATE=0 skips it at run time.
RUN cd /opt/depot_tools \
 && bash -c 'source ./cipd_bin_setup.sh && cipd_bin_setup && source ./bootstrap_python3 && bootstrap_python3' \
 && vpython3 -c 'import sys; print("vpython3", sys.version.split()[0])'

WORKDIR /chromium
CMD ["bash"]
