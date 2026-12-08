//! Certificate details for the security state (connection-security).

use crate::policy::format_fingerprint;
use glib::prelude::*;
use vb_engine::{CertificateInfo, MixedContent, SecurityInfo};
use webkit2gtk::{WebView, WebViewExt};

/// The details of a server certificate, from GIO's certificate properties (GLib 2.70+).
pub(crate) fn certificate_info(cert: &gio::TlsCertificate) -> Option<CertificateInfo> {
    let subject: Option<String> = cert.property("subject-name");
    let issuer: Option<String> = cert.property("issuer-name");
    let from: Option<glib::DateTime> = cert.property("not-valid-before");
    let to: Option<glib::DateTime> = cert.property("not-valid-after");
    let der: Option<glib::ByteArray> = cert.property("certificate");
    let hex = glib::compute_checksum_for_data(glib::ChecksumType::Sha256, der?.as_ref())?;
    Some(CertificateInfo {
        subject: subject.unwrap_or_default(),
        issuer: issuer.unwrap_or_default(),
        valid_from_ms: from.map(|d| d.to_unix() * 1000).unwrap_or(0),
        valid_to_ms: to.map(|d| d.to_unix() * 1000).unwrap_or(0),
        sha256_fingerprint: format_fingerprint(&hex),
    })
}

/// The security state of the document `web` just committed.
pub(crate) fn security_info(web: &WebView) -> SecurityInfo {
    match web.tls_info() {
        Some((cert, errors)) => SecurityInfo {
            certificate: certificate_info(&cert),
            certificate_errors: !errors.is_empty(),
            mixed_content: MixedContent::None,
        },
        None => SecurityInfo {
            certificate: None,
            certificate_errors: false,
            mixed_content: MixedContent::None,
        },
    }
}
