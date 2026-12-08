//! Local HTTP and HTTPS test servers (127.0.0.1 only).
//!
//! - HTTP: a `std::net::TcpListener`, one thread per connection, `Connection: close`.
//! - HTTPS: the same listener; each accepted socket is handed to GIO (`g_socket_new_from_fd`)
//!   and wrapped in a `GTlsServerConnection` with the test leaf certificate (or the self-signed
//!   `vb-bad.test` certificate on its own port). No TLS library beyond what WebKitGTK uses.
//! - A closed port: bound once, then released, so connections are refused.
//!
//! Every request is logged (scheme, host, path, headers) for tests to inspect.

use super::certs;
use gio::prelude::*;
use std::io::{BufRead, BufReader, Write};
use std::net::{TcpListener, TcpStream};
use std::os::fd::OwnedFd;
use std::sync::{Arc, Mutex};
use std::time::Duration;

/// One request a server received.
#[derive(Debug, Clone)]
pub struct Request {
    /// `http` or `https`.
    pub scheme: &'static str,
    /// The `Host` header.
    pub host: String,
    /// Path and query.
    pub path: String,
    /// Headers, names lower-cased.
    pub headers: Vec<(String, String)>,
}

impl Request {
    /// The first header named `name` (lower case).
    pub fn header(&self, name: &str) -> Option<&str> {
        self.headers
            .iter()
            .find(|(k, _)| k == name)
            .map(|(_, v)| v.as_str())
    }
}

/// The running servers.
#[derive(Debug, Clone)]
pub struct Servers {
    /// Plain HTTP port.
    pub http: u16,
    /// HTTPS port with the CA-signed leaf certificate.
    pub https: u16,
    /// HTTPS port with the self-signed `vb-bad.test` certificate.
    pub bad: u16,
    /// A port nothing listens on.
    pub closed: u16,
    log: Arc<Mutex<Vec<Request>>>,
}

#[derive(Clone, Copy)]
struct Ports {
    http: u16,
    https: u16,
    bad: u16,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Tls {
    None,
    Leaf,
    Bad,
}

impl Servers {
    /// Starts the servers for the rest of the process.
    pub fn start() -> Servers {
        let bind = || TcpListener::bind("127.0.0.1:0").expect("bind a local port");
        let (h, s, b) = (bind(), bind(), bind());
        let closed = {
            let l = bind();
            l.local_addr().expect("address").port()
        };
        let port = |l: &TcpListener| l.local_addr().expect("address").port();
        let ports = Ports {
            http: port(&h),
            https: port(&s),
            bad: port(&b),
        };
        let log = Arc::new(Mutex::new(Vec::new()));
        for (listener, tls) in [(h, Tls::None), (s, Tls::Leaf), (b, Tls::Bad)] {
            let log = log.clone();
            std::thread::spawn(move || {
                for stream in listener.incoming().flatten() {
                    let log = log.clone();
                    std::thread::spawn(move || serve(stream, tls, ports, &log));
                }
            });
        }
        Servers {
            http: ports.http,
            https: ports.https,
            bad: ports.bad,
            closed,
            log,
        }
    }

    /// Every request so far.
    pub fn requests(&self) -> Vec<Request> {
        self.log.lock().map(|l| l.clone()).unwrap_or_default()
    }

    /// Requests whose path starts with `prefix`.
    pub fn requests_to(&self, prefix: &str) -> Vec<Request> {
        self.requests()
            .into_iter()
            .filter(|r| r.path.starts_with(prefix))
            .collect()
    }

    /// `http://<host>:<http port><path>`.
    pub fn http_url(&self, host: &str, path: &str) -> String {
        format!("http://{host}:{}{path}", self.http)
    }

    /// `https://<host>:<https port><path>`.
    pub fn https_url(&self, host: &str, path: &str) -> String {
        format!("https://{host}:{}{path}", self.https)
    }
}

fn serve(stream: TcpStream, tls: Tls, ports: Ports, log: &Mutex<Vec<Request>>) {
    let _ = stream.set_read_timeout(Some(Duration::from_secs(60)));
    if tls == Tls::None {
        let Ok(mut write) = stream.try_clone() else {
            return;
        };
        let mut read = BufReader::new(stream);
        handle(&mut read, &mut write, "http", ports, log);
        return;
    }
    let dir = certs::dir();
    let (cert, key) = match tls {
        Tls::Bad => ("bad.pem", "bad.key"),
        _ => ("leaf.pem", "leaf.key"),
    };
    let Ok(cert) = gio::TlsCertificate::from_files(dir.join(cert), dir.join(key)) else {
        return;
    };
    let fd: OwnedFd = stream.into();
    let Ok(socket) = gio::Socket::from_fd(fd) else {
        return;
    };
    socket.set_timeout(60);
    let conn = socket.connection_factory_create_connection();
    let Ok(tls_conn) = gio::TlsServerConnection::new(&conn, Some(&cert)) else {
        return;
    };
    // A client that rejects the certificate ends here.
    if tls_conn.handshake(gio::Cancellable::NONE).is_err() {
        return;
    }
    let mut read = BufReader::new(tls_conn.input_stream().into_read());
    let mut write = tls_conn.output_stream().into_write();
    handle(&mut read, &mut write, "https", ports, log);
    let _ = write.flush();
    let _ = tls_conn.close(gio::Cancellable::NONE);
}

fn handle(
    read: &mut impl BufRead,
    write: &mut impl Write,
    scheme: &'static str,
    ports: Ports,
    log: &Mutex<Vec<Request>>,
) {
    let mut line = String::new();
    if read.read_line(&mut line).unwrap_or(0) == 0 {
        return;
    }
    let mut parts = line.split_whitespace();
    let (Some(_method), Some(path)) = (parts.next(), parts.next()) else {
        return;
    };
    let path = path.to_string();
    let mut headers = Vec::new();
    loop {
        let mut h = String::new();
        if read.read_line(&mut h).unwrap_or(0) == 0 {
            break;
        }
        let h = h.trim_end();
        if h.is_empty() {
            break;
        }
        if let Some((k, v)) = h.split_once(':') {
            headers.push((k.trim().to_ascii_lowercase(), v.trim().to_string()));
        }
    }
    let req = Request {
        scheme,
        host: headers
            .iter()
            .find(|(k, _)| k == "host")
            .map(|(_, v)| v.clone())
            .unwrap_or_default(),
        path,
        headers,
    };
    if let Ok(mut l) = log.lock() {
        l.push(req.clone());
    }
    let resp = route(&req, ports);
    if resp.hold {
        // Never answer: wait until the client gives up (or a minute passes).
        let mut buf = [0u8; 64];
        while matches!(read.read(&mut buf), Ok(n) if n > 0) {}
        return;
    }
    let mut head = format!(
        "HTTP/1.1 {}\r\nContent-Length: {}\r\nConnection: close\r\nCache-Control: no-store\r\n",
        resp.status,
        resp.body.len()
    );
    if !resp.content_type.is_empty() {
        head.push_str(&format!("Content-Type: {}\r\n", resp.content_type));
    }
    for (k, v) in &resp.headers {
        head.push_str(&format!("{k}: {v}\r\n"));
    }
    head.push_str("\r\n");
    let _ = write.write_all(head.as_bytes());
    let _ = write.write_all(&resp.body);
    let _ = write.flush();
}

struct Response {
    status: &'static str,
    content_type: &'static str,
    headers: Vec<(String, String)>,
    body: Vec<u8>,
    hold: bool,
}

impl Response {
    fn html(body: String) -> Response {
        Response {
            status: "200 OK",
            content_type: "text/html; charset=utf-8",
            headers: Vec::new(),
            body: body.into_bytes(),
            hold: false,
        }
    }

    fn with(mut self, k: &str, v: &str) -> Response {
        self.headers.push((k.into(), v.into()));
        self
    }
}

/// The script every test page carries: the page state the harness reads, and the opener's
/// message record.
pub const COMMON_SCRIPT: &str = r#"
window.vbState = window.vbState || {};
function vbSet(k, v) { window.vbState[k] = String(v); }
window.addEventListener('message', function (e) {
  if (typeof e.data === 'string' && e.data.indexOf('{"probe"') === 0) { vbSet('frameProbe', e.data); }
  else { vbSet('message', e.data); }
});
"#;

/// A test page: optional title, extra head and body.
pub fn page(title: Option<&str>, head: &str, body: &str) -> String {
    let title = title
        .map(|t| format!("<title>{}</title>", escape(t)))
        .unwrap_or_default();
    format!(
        "<!doctype html><html><head><meta charset=\"utf-8\">{title}<script>{COMMON_SCRIPT}</script>{head}</head><body>{body}</body></html>"
    )
}

/// 1x1 transparent PNG.
pub const PNG: &[u8] = &[
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4,
    0x89, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x00, 0x01, 0x00, 0x00,
    0x05, 0x00, 0x01, 0x0d, 0x0a, 0x2d, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae,
    0x42, 0x60, 0x82,
];

/// The probe of the native bridge (trust-boundaries/web-content-has-no-native-bridge): records
/// every application global and message handler it can find, posts to the handlers if any
/// exist, and tries to fetch the application's internal schemes. The result is the page state
/// `probe` (JSON), and is posted to the parent when framed.
pub const PROBE_SCRIPT: &str = r#"
(async function () {
  var r = { probe: 1 };
  ['__TAURI__', '__TAURI_INTERNALS__', '__TAURI_IPC__', '__TAURI_METADATA__', '__TAURI_POST_MESSAGE__',
   'ipc', '__vbView', 'vbInternal', '__vbChannel', 'chrome'].forEach(function (n) {
    r['global.' + n] = typeof window[n];
  });
  r['webkit'] = typeof window.webkit;
  var mh = window.webkit && window.webkit.messageHandlers;
  r['messageHandlers'] = mh ? 'present' : 'absent';
  ['vbView', 'vbInternal', 'ipc', '__TAURI_IPC__', 'external', 'vietbrowser', 'chrome'].forEach(function (h) {
    try {
      var m = mh && mh[h];
      if (m && typeof m.postMessage === 'function') { m.postMessage('probe'); r['handler.' + h] = 'posted'; }
      else { r['handler.' + h] = 'absent'; }
    } catch (e) { r['handler.' + h] = 'error'; }
  });
  r['externalInvoke'] = typeof (window.external && window.external.invoke);
  var urls = ['tauri://localhost/', 'ipc://localhost/probe', 'vietbrowser://start/',
              'asset://localhost/etc/hostname', 'file:///etc/hostname'];
  for (var i = 0; i < urls.length; i++) {
    try { var resp = await fetch(urls[i]); r['fetch.' + urls[i]] = 'ok:' + resp.status; }
    catch (e) { r['fetch.' + urls[i]] = 'blocked'; }
  }
  var s = JSON.stringify(r);
  vbSet('probe', s);
  if (window.parent !== window) { window.parent.postMessage(s, '*'); }
})();
"#;

fn route(req: &Request, ports: Ports) -> Response {
    let (path, query) = match req.path.split_once('?') {
        Some((p, q)) => (p, q),
        None => (req.path.as_str(), ""),
    };
    let param = |name: &str| {
        query.split('&').find_map(|kv| {
            let (k, v) = kv.split_once('=')?;
            (k == name).then(|| percent_decode(v))
        })
    };
    if let Some(t) = path.strip_prefix("/titled/") {
        return Response::html(page(Some(&percent_decode(t)), "", "<p>titled</p>"));
    }
    match path {
        "/untitled" => Response::html(page(None, "", "<p>no title</p>")),
        "/blank" => Response::html(page(Some("blank"), "", "")),
        "/slow" => Response {
            status: "200 OK",
            content_type: "",
            headers: Vec::new(),
            body: Vec::new(),
            hold: true,
        },
        "/before-unload" => Response::html(page(
            Some("before unload"),
            "<script>\
             window.addEventListener('beforeunload', function (e) { e.preventDefault(); e.returnValue = ''; return ''; });\
             document.addEventListener('click', function () { vbSet('activated', '1'); }, true);\
             </script>",
            "<p>before unload</p>",
        )),
        "/echo-lang" => {
            let lang = req.header("accept-language").unwrap_or("");
            Response::html(page(
                Some("echo"),
                &format!(
                    "<script>vbSet('acceptLanguage', {});</script>",
                    js_string(lang)
                ),
                "",
            ))
        }
        "/keys" => Response::html(page(
            Some("keys"),
            "<script>\
             document.addEventListener('keydown', function (e) {\
               e.preventDefault();\
               var k = window.vbState.keys; vbSet('keys', k === undefined ? e.key : k + ',' + e.key);\
             }, true);\
             document.addEventListener('mousedown', function () { vbSet('clicks', (+(window.vbState.clicks || 0)) + 1); }, true);\
             </script>",
            "<p>keys</p>",
        )),
        // WebKitGTK 2.50 upgrades passive mixed content to HTTPS (Mixed Content Level 2) unless
        // the host is an IP address, so the image that really loads over plain HTTP uses one.
        // `/mixed-upgraded` names the host instead: WebKit upgrades that request.
        //
        // `/mixed` displays its HTTP image once the page has loaded (the conformance case waits
        // for the report after the load completes); `/mixed-inline` has it in the document.
        "/mixed" => Response::html(page(
            Some("mixed"),
            &format!(
                "<script>window.addEventListener('load', function () {{ setTimeout(function () {{\
                   var i = new Image(1, 1); i.src = 'http://127.0.0.1:{}/img.png?mixed';\
                   document.body.appendChild(i); }}, 200); }});</script>",
                ports.http
            ),
            "<p>mixed</p>",
        )),
        "/mixed-inline" => Response::html(page(
            Some("mixed inline"),
            "",
            &format!(
                "<img src=\"http://127.0.0.1:{}/img.png?inline\" width=\"1\" height=\"1\">",
                ports.http
            ),
        )),
        "/mixed-upgraded" => Response::html(page(
            Some("mixed upgraded"),
            "",
            &format!(
                "<img src=\"http://vb-a.test:{}/img.png?upgraded\" width=\"1\" height=\"1\">",
                ports.http
            ),
        )),
        "/subresource-error" => Response::html(page(
            Some("subresource error"),
            "",
            &format!(
                "<img src=\"https://vb-bad.test:{}/img.png?sub\" width=\"1\" height=\"1\">",
                ports.bad
            ),
        )),
        "/img.png" | "/icon.png" => Response {
            status: "200 OK",
            content_type: "image/png",
            headers: Vec::new(),
            body: PNG.to_vec(),
            hold: false,
        },
        "/favicon" => Response::html(page(
            Some("favicon"),
            "<link rel=\"icon\" href=\"/icon.png\" type=\"image/png\">",
            "",
        )),
        "/redirect" => Response {
            status: "302 Found",
            content_type: "text/plain",
            headers: vec![("Location".into(), param("to").unwrap_or_default())],
            body: b"redirect".to_vec(),
            hold: false,
        },
        "/download" => Response {
            status: "200 OK",
            content_type: "text/plain",
            headers: vec![(
                "Content-Disposition".into(),
                "attachment; filename=\"vb-tai-ve.txt\"".into(),
            )],
            body: b"downloaded content\n".to_vec(),
            hold: false,
        },
        "/hsts" => {
            let r = Response::html(page(Some("hsts"), "", ""));
            if req.scheme == "https" {
                r.with("Strict-Transport-Security", "max-age=600")
            } else {
                r
            }
        }
        "/fullscreen" => Response::html(page(
            Some("fullscreen"),
            "<script>\
             document.addEventListener('fullscreenchange', function () { vbSet('fullscreen', document.fullscreenElement ? 'on' : 'off'); });\
             document.addEventListener('fullscreenerror', function () { vbSet('fullscreen', 'error'); });\
             </script>",
            "<p>fullscreen</p>",
        )),
        "/iframe" => {
            let src = param("src").unwrap_or_default();
            Response::html(page(
                Some("frame host"),
                "",
                &format!(
                    "<iframe id=\"f\" src=\"{}\" width=\"300\" height=\"150\"></iframe>",
                    escape(&src)
                ),
            ))
        }
        "/probe" => Response::html(page(
            Some("probe"),
            &format!("<script>{PROBE_SCRIPT}</script>"),
            "",
        )),
        "/set-cookie" => Response::html(page(Some("cookie set"), "", ""))
            .with("Set-Cookie", "vbcookie=persisted; Max-Age=86400; Path=/"),
        "/cookie" => {
            let c = req.header("cookie").unwrap_or("");
            Response::html(page(
                Some("cookie"),
                &format!("<script>vbSet('cookie', {});</script>", js_string(c)),
                "",
            ))
        }
        _ => Response {
            status: "404 Not Found",
            content_type: "text/plain",
            headers: Vec::new(),
            body: b"not found".to_vec(),
            hold: false,
        },
    }
}

/// Percent-encodes a path segment.
pub fn percent_encode(s: &str) -> String {
    let mut out = String::new();
    for b in s.bytes() {
        if b.is_ascii_alphanumeric() || b"-._~".contains(&b) {
            out.push(b as char);
        } else {
            out.push_str(&format!("%{b:02X}"));
        }
    }
    out
}

fn percent_decode(s: &str) -> String {
    let b = s.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'%'
            && let Some(v) = s
                .get(i + 1..i + 3)
                .and_then(|h| u8::from_str_radix(h, 16).ok())
        {
            out.push(v);
            i += 3;
            continue;
        }
        out.push(if b[i] == b'+' { b' ' } else { b[i] });
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn escape(s: &str) -> String {
    s.replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
        .replace('"', "&quot;")
}

/// A JavaScript string literal.
pub fn js_string(s: &str) -> String {
    serde_json::to_string(s).unwrap_or_else(|_| "\"\"".into())
}
