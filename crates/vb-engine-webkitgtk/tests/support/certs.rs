//! A throwaway certificate authority and server certificates, generated with `openssl` once per
//! test-binary run into a new directory under `/tmp` (never committed, removed when the parent
//! exits). The hermetic child trusts only this CA.
//!
//! - `ca.pem`: the test CA.
//! - `leaf.pem`/`leaf.key`: signed by the CA for `vb-a.test`, `vb-b.test` and `vb-hsts.test`
//!   (served as `vb-wrong.test` too, which gives a hostname mismatch).
//! - `bad.pem`/`bad.key`: self-signed for `vb-bad.test` (an untrusted issuer).

use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::OnceLock;

static DIR: OnceLock<tempfile::TempDir> = OnceLock::new();

/// The certificate directory: the one the parent passed to this child, or a fresh one.
pub fn dir() -> PathBuf {
    if let Ok(d) = std::env::var(super::child::CERTS_VAR) {
        return PathBuf::from(d);
    }
    DIR.get_or_init(|| {
        let d = tempfile::Builder::new()
            .prefix("vbl3-certs-")
            .tempdir_in("/tmp")
            .expect("certificate directory");
        generate(d.path());
        d
    })
    .path()
    .to_path_buf()
}

fn openssl(dir: &Path, args: &[&str]) {
    let out = Command::new("openssl")
        .args(args)
        .current_dir(dir)
        .output()
        .expect("openssl is installed");
    assert!(
        out.status.success(),
        "openssl {args:?} failed: {}",
        String::from_utf8_lossy(&out.stderr)
    );
}

fn generate(dir: &Path) {
    let key = |name: &str| {
        openssl(
            dir,
            &[
                "genpkey",
                "-algorithm",
                "EC",
                "-pkeyopt",
                "ec_paramgen_curve:P-256",
                "-out",
                name,
            ],
        )
    };
    key("ca.key");
    openssl(
        dir,
        &[
            "req",
            "-x509",
            "-new",
            "-key",
            "ca.key",
            "-sha256",
            "-days",
            "30",
            "-subj",
            "/CN=VietBrowser L3 Test CA",
            "-addext",
            "basicConstraints=critical,CA:TRUE",
            "-addext",
            "keyUsage=critical,keyCertSign,cRLSign",
            "-out",
            "ca.pem",
        ],
    );
    key("leaf.key");
    openssl(
        dir,
        &[
            "req",
            "-new",
            "-key",
            "leaf.key",
            "-subj",
            "/CN=vb-a.test",
            "-out",
            "leaf.csr",
        ],
    );
    std::fs::write(
        dir.join("leaf.ext"),
        "subjectAltName=DNS:vb-a.test,DNS:vb-b.test,DNS:vb-hsts.test\n\
         basicConstraints=CA:FALSE\n\
         keyUsage=critical,digitalSignature\n\
         extendedKeyUsage=serverAuth\n",
    )
    .expect("leaf extensions");
    openssl(
        dir,
        &[
            "x509",
            "-req",
            "-in",
            "leaf.csr",
            "-CA",
            "ca.pem",
            "-CAkey",
            "ca.key",
            "-CAcreateserial",
            "-days",
            "30",
            "-sha256",
            "-extfile",
            "leaf.ext",
            "-out",
            "leaf.pem",
        ],
    );
    key("bad.key");
    openssl(
        dir,
        &[
            "req",
            "-x509",
            "-new",
            "-key",
            "bad.key",
            "-sha256",
            "-days",
            "30",
            "-subj",
            "/CN=vb-bad.test",
            "-addext",
            "subjectAltName=DNS:vb-bad.test",
            "-out",
            "bad.pem",
        ],
    );
    // The CA key is not needed after signing.
    let _ = std::fs::remove_file(dir.join("ca.key"));
}
