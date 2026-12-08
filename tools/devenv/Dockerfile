# Reproducible VietBrowser development environment (design D13, AC9).
#   docker build -f tools/devenv/Dockerfile --target base  -t vietbrowser-devenv:local .
#   docker build -f tools/devenv/Dockerfile --target check --no-cache .   # clean-room `cargo xtask check`
FROM ubuntu:22.04 AS base
ARG NODE_VERSION=26.14.0
ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8 LC_ALL=C.UTF-8 TZ=Etc/UTC

RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl xz-utils git libatomic1 \
 && rm -rf /var/lib/apt/lists/*

# Node.js (pinned, checksum-verified official tarball; Ubuntu's packaged Node is too old)
RUN cd /tmp \
 && curl -fsSLO "https://nodejs.org/dist/v${NODE_VERSION}/node-v${NODE_VERSION}-linux-x64.tar.xz" \
 && curl -fsSL "https://nodejs.org/dist/v${NODE_VERSION}/SHASUMS256.txt" | grep " node-v${NODE_VERSION}-linux-x64.tar.xz\$" | sha256sum -c - \
 && mkdir -p /opt/node && tar -xJf "node-v${NODE_VERSION}-linux-x64.tar.xz" -C /opt/node --strip-components=1 \
 && rm "node-v${NODE_VERSION}-linux-x64.tar.xz"
ENV PATH=/opt/node/bin:$PATH

# System packages via the same script developers run on the host; the second run must report no changes.
COPY scripts/setup-ubuntu.sh /setup/scripts/setup-ubuntu.sh
COPY ui/package.json ui/package-lock.json /setup/ui/
RUN cd /setup/ui && npm ci --ignore-scripts --no-audit --no-fund \
 && /setup/scripts/setup-ubuntu.sh \
 && /setup/scripts/setup-ubuntu.sh | tee /tmp/second-run.txt \
 && grep -q "no changes" /tmp/second-run.txt \
 && rm -rf /var/lib/apt/lists/*

# Playwright browsers (Chromium + WebKit) in a shared location; writable because `playwright install`
# (run by `cargo xtask check`) takes a lock there even when the browsers are present
ENV PLAYWRIGHT_BROWSERS_PATH=/opt/ms-playwright
RUN cd /setup/ui && npx playwright install chromium webkit && chmod -R a+rwX /opt/ms-playwright

# Rust toolchains and pinned cargo tools (same script as on the host)
ENV RUSTUP_HOME=/opt/rustup CARGO_HOME=/opt/cargo PATH=/opt/cargo/bin:$PATH
COPY rust-toolchain.toml .nvmrc /setup/
COPY scripts/install-toolchains.sh /setup/scripts/install-toolchains.sh
RUN /setup/scripts/install-toolchains.sh \
 && rm -rf /opt/cargo/registry /opt/cargo/git \
 && chmod -R a+rX /opt/rustup /opt/cargo

# Cache directories for `cargo xtask devenv run`, which mounts named volumes here and runs as the
# host user; Docker initializes a new named volume from the image directory, permissions included.
RUN mkdir -p /cache/home /cache/target && chmod 1777 /cache/home /cache/target

WORKDIR /work

# Clean-room local gate on a fresh copy of the repository (AC9)
FROM base AS check
COPY . /work
RUN cargo xtask check
