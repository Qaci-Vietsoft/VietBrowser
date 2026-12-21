# VietBrowser desktop image (development build)

The Linux development build of VietBrowser in a small Debian desktop, shown in
your web browser through noVNC. Use it to try the browser on a machine without
a Linux desktop, for example a Mac with Docker Desktop.

This is a development build, not a release: keep the image in a private
repository and do not share it publicly.

## Run

```sh
docker run --rm --shm-size 2g --security-opt seccomp=unconfined \
  -p 127.0.0.1:6080:6080 IMAGE
```

Then open <http://localhost:6080/vietbrowser.html>. It connects by itself.

- `--security-opt seccomp=unconfined` lifts only Docker's own syscall filter,
  so that Chromium can start its sandbox, which then applies its own filters.
  Never add `--no-sandbox`.
- `--shm-size 2g`: Chromium needs shared memory. Without it the start script
  falls back to `/tmp`, which is slower.
- `-p 127.0.0.1:6080:6080` makes the desktop reachable only from your own
  machine. The VNC server has no password, so do not publish the port on all
  interfaces.
- English interface: add `-e LANGUAGE=en`. Screen size: `-e SCREEN=1600x1000x24`.
- The profile lives in the container and is deleted when it stops (`--rm`).
  To keep it, add `-v vietbrowser-profile:/home/vietbrowser/.config`
  (the profile is `~/.config/vietbrowser-dev`).
- The browser is `/opt/vietbrowser/vietbrowser`, and its processes are named
  `vietbrowser`. Images built before 2026-12-21 ran `/opt/vietbrowser/chrome`;
  a profile kept in a volume carries over to the newer image.

If the page shows a noVNC error such as `SyntaxError: ... does not provide an
export named ...`, your browser is using files it cached from another noVNC
version at the same address (images built before 2026-12-10 allowed that).
Open the page in a private window, or clear the browser's cache for
`localhost`.

### Apple Silicon Macs (M1 and later)

The image is built for `linux/amd64`. Docker Desktop runs it under emulation:
turn on **Settings > General > Use Rosetta for x86_64/amd64 emulation on Apple
Silicon**, and add `--platform linux/amd64` to `docker pull` and `docker run`.
Expect it to be slower than on an Intel Mac. The developer ran it on an Apple
Silicon Mac on 2026-12-18; it has not been measured there.

If the desktop stays black and the browser keeps restarting, a profile kept
in a volume is still locked by an earlier container, whose host name was
different. Add `--hostname vietbrowser` to `docker run`, so that every
container has the same name, or remove the lock once:
`docker exec <container> sh -c 'rm -f /home/vietbrowser/.config/vietbrowser-dev/Singleton*'`.

### Claude in Chrome (the easiest way)

Anthropic's extension works in the container's browser, with no commands to
type. In the browser, open the **AI extension** panel (the toolbar's AI
button), choose Claude, press **Install Claude in Chrome** and add it from the
Chrome Web Store page that opens. Then **Open Claude in Chrome** opens it in
the side panel; sign in to Claude there. It needs a paid Claude plan, and
Anthropic supports it officially only in Google Chrome. It follows its own
rules, not VietBrowser's. See
[the help page](../../docs/help/ai-agent.en.md#claude-in-chrome). To keep it
installed and signed in, keep the profile in a volume (above).

### Claude Code (development builds, for developers)

Claude Code on your own machine can control the browser in the container.
Turn on **Settings > AI in VietBrowser > Let Claude control the browser** in
the container's browser, then, with `--name vietbrowser` added to `docker run`:

```sh
claude mcp add vietbrowser -- docker exec -i vietbrowser /opt/vietbrowser/vietbrowser-agent-mcp
```

The browser asks you, in the desktop, to allow the connection and each site.
The channel between the connector and the browser stays in the container. See
[the help page](../../docs/help/ai-agent.en.md).

## What it is not

- Not a macOS build: the browser is the Linux build, drawn in a Linux desktop.
  macOS behaviour (menus, keychain, input methods) is not tested here.
- Rendering is software only (no GPU), and video and audio go through VNC, so
  playback is not representative.
- Vietnamese typing goes through your keyboard via VNC, not through an input
  method inside the container, so it is not a test of Telex or IBus.

## Build (maintainers)

On the build server, after building `chrome` for `out/linux-dev`:

```sh
python3 fork/scripts/desktop_image.py build    # stages the files, builds vietbrowser-desktop:<version>-dev-<commit>
python3 fork/scripts/desktop_image.py smoke    # starts it, checks the viewer, the browser and its sandbox, saves a screenshot
python3 fork/scripts/desktop_image.py push --image vietbrowser-desktop:TAG \
  --repository USER/REPO --private-confirmed   # private repositories only
```
