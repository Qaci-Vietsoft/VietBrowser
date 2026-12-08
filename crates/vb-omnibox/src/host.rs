//! Host facts used by classification: `localhost`, local-network addresses and public suffixes.

use std::net::{Ipv4Addr, Ipv6Addr};

/// Whether `domain` (ASCII, lower case, without a trailing dot) is `localhost` or a name under
/// it, which resolve to the loopback interface (RFC 6761).
pub(crate) fn is_localhost(domain: &str) -> bool {
    domain == "localhost" || domain.ends_with(".localhost")
}

/// Whether `domain` (ASCII, lower case, without a trailing dot) has at least two labels and ends
/// in a suffix listed in the bundled Public Suffix List (ICANN or private section).
pub(crate) fn has_known_suffix(domain: &str) -> bool {
    domain.contains('.') && psl::suffix(domain.as_bytes()).is_some_and(|s| s.is_known())
}

/// IPv4 addresses that are loopback (127/8), private (10/8, 172.16/12, 192.168/16), link-local
/// (169.254/16) or unspecified (0.0.0.0, the "all interfaces" address local servers print).
/// They are served over plain HTTP by default.
pub(crate) fn is_local_ipv4(addr: Ipv4Addr) -> bool {
    addr.is_loopback() || addr.is_private() || addr.is_link_local() || addr.is_unspecified()
}

/// IPv6 addresses that are loopback (`::1`), unspecified (`::`), unique local (fc00::/7) or
/// link-local (fe80::/10), and IPv4-mapped forms of local IPv4 addresses.
pub(crate) fn is_local_ipv6(addr: Ipv6Addr) -> bool {
    if let Some(v4) = addr.to_ipv4_mapped() {
        return is_local_ipv4(v4);
    }
    addr.is_loopback()
        || addr.is_unspecified()
        || addr.is_unique_local()
        || addr.is_unicast_link_local()
}
