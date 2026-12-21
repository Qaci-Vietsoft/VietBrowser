"""Viewer check for the desktop image, run inside the container by
desktop_image.py smoke: python3 - URL < desktop_viewer_check.py

Opens URL in headless VietBrowser with a new profile (so nothing comes from a
browser cache), through the DevTools protocol, and waits up to 20 s for the
noVNC viewer to connect. Prints one JSON line: connected, the viewer's status
text, and any script errors (for example a SyntaxError from mixed noVNC
versions). Standard library only, as the image has no other Python packages.
"""
import base64, json, os, socket, struct, subprocess, sys, time, urllib.request

url = sys.argv[1]
port = 9333
browser = subprocess.Popen(
    ["/opt/vietbrowser/vietbrowser", "--headless=new", f"--remote-debugging-port={port}",
     f"--user-data-dir=/tmp/viewer-check-{os.getpid()}-{time.time_ns()}", "--no-first-run", "about:blank"],
    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
result = {"url": url, "connected": False, "status": "", "html_class": "", "errors": []}
try:
    for _ in range(50):
        try:
            pages = json.load(urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=1))
            ws_url = next(p["webSocketDebuggerUrl"] for p in pages if p["type"] == "page")
            break
        except Exception:
            time.sleep(0.2)
    path = ws_url.split(str(port), 1)[1]
    sock = socket.create_connection(("127.0.0.1", port), timeout=5)
    key = base64.b64encode(os.urandom(16)).decode()
    sock.sendall((f"GET {path} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\n"
                  f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
    buf = b""
    while b"\r\n\r\n" not in buf:
        buf += sock.recv(4096)
    buf = buf.split(b"\r\n\r\n", 1)[1]

    def send(obj):
        data = json.dumps(obj).encode()
        mask = os.urandom(4)
        n = len(data)
        head = bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0x80 | 126]) + struct.pack(">H", n))
        sock.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))

    def recv():
        global buf
        def need(k):
            global buf
            while len(buf) < k:
                chunk = sock.recv(65536)
                if not chunk:
                    raise EOFError
                buf += chunk
        need(2)
        n = buf[1] & 0x7F
        off = 2
        if n == 126:
            need(4); n = struct.unpack(">H", buf[2:4])[0]; off = 4
        elif n == 127:
            need(10); n = struct.unpack(">Q", buf[2:10])[0]; off = 10
        need(off + n)
        msg, buf = buf[off:off + n], buf[off + n:]
        return json.loads(msg)

    next_id = [0]
    def call(method, params=None):
        next_id[0] += 1
        send({"id": next_id[0], "method": method, "params": params or {}})
        while True:
            msg = recv()
            if msg.get("method") == "Runtime.exceptionThrown":
                d = msg["params"]["exceptionDetails"]
                result["errors"].append((d.get("exception", {}).get("description") or d.get("text", ""))[:300])
            if msg.get("id") == next_id[0]:
                return msg.get("result", {})

    call("Runtime.enable")
    call("Page.navigate", {"url": url})
    deadline = time.time() + 20
    while time.time() < deadline:
        r = call("Runtime.evaluate", {"expression":
            "JSON.stringify([document.documentElement.className,"
            " (document.getElementById('noVNC_status')||{}).textContent||''])",
            "returnByValue": True})
        try:
            cls, status = json.loads(r["result"]["value"])
        except Exception:
            cls, status = "", ""
        result["html_class"], result["status"] = cls, status.strip()
        if "noVNC_connected" in cls.split():
            result["connected"] = True
            break
        time.sleep(0.5)
finally:
    browser.terminate()
print(json.dumps(result, ensure_ascii=False))
