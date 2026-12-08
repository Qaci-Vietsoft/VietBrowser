//! Engine processes seen through `/proc` (engine-host/browser-process-failure-recovery).
//!
//! WebKitGTK restarts a killed network process silently and offers no signal for it, so the
//! adapter watches the content context's network process itself. It is the
//! `WebKitNetworkProcess` child of this process that has files open in the content
//! environment's data directories (each context has its own network process).

use std::path::Path;

/// A process from `/proc/<pid>/stat`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(crate) struct Proc {
    pub pid: i32,
    pub ppid: i32,
    pub comm: String,
    pub state: char,
    pub start_ticks: u64,
}

/// Parses `/proc/<pid>/stat` text.
pub(crate) fn parse_stat(text: &str) -> Option<Proc> {
    let open = text.find('(')?;
    let close = text.rfind(')')?;
    let pid = text[..open].trim().parse().ok()?;
    let comm = text[open + 1..close].to_string();
    let rest: Vec<&str> = text[close + 1..].split_whitespace().collect();
    // Fields after the name: state(3) ppid(4) ... starttime(22).
    let state = rest.first()?.chars().next()?;
    let ppid = rest.get(1)?.parse().ok()?;
    let start_ticks = rest.get(19)?.parse().ok()?;
    Some(Proc {
        pid,
        ppid,
        comm,
        state,
        start_ticks,
    })
}

/// Every process.
pub(crate) fn all() -> Vec<Proc> {
    let Ok(dir) = std::fs::read_dir("/proc") else {
        return Vec::new();
    };
    dir.flatten()
        .filter(|e| {
            e.file_name()
                .to_string_lossy()
                .bytes()
                .all(|b| b.is_ascii_digit())
        })
        .filter_map(|e| std::fs::read_to_string(e.path().join("stat")).ok())
        .filter_map(|t| parse_stat(&t))
        .collect()
}

/// Whether `pid` is alive (not gone and not a zombie).
pub(crate) fn alive(pid: i32) -> bool {
    std::fs::read_to_string(format!("/proc/{pid}/stat"))
        .ok()
        .and_then(|t| parse_stat(&t))
        .is_some_and(|p| p.state != 'Z' && p.state != 'X')
}

/// Whether `pid` has a file open under one of `dirs`.
fn has_file_under(pid: i32, dirs: &[&Path]) -> bool {
    let Ok(fds) = std::fs::read_dir(format!("/proc/{pid}/fd")) else {
        return false;
    };
    fds.flatten()
        .filter_map(|fd| std::fs::read_link(fd.path()).ok())
        .any(|target| dirs.iter().any(|d| target.starts_with(d)))
}

/// The newest live network process child of this process that uses `dirs`, skipping `exclude`.
pub(crate) fn network_process(dirs: &[&Path], exclude: &[i32]) -> Option<i32> {
    let me = std::process::id() as i32;
    let mut candidates: Vec<Proc> = all()
        .into_iter()
        .filter(|p| p.ppid == me && p.comm.starts_with("WebKitNetworkPr"))
        .filter(|p| p.state != 'Z' && !exclude.contains(&p.pid))
        .filter(|p| has_file_under(p.pid, dirs))
        .collect();
    candidates.sort_by_key(|p| p.start_ticks);
    candidates.last().map(|p| p.pid)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stat_lines_parse_with_odd_names() {
        let line = "1234 (WebKitNetworkPr) S 1000 1234 1000 0 -1 4194560 100 0 0 0 1 2 0 0 20 0 \
                    10 0 98765 1000000 200 18446744073709551615";
        let p = parse_stat(line).unwrap();
        assert_eq!(
            p,
            Proc {
                pid: 1234,
                ppid: 1000,
                comm: "WebKitNetworkPr".into(),
                state: 'S',
                start_ticks: 98765,
            }
        );
        let odd = "7 (a) b (c)) Z 1 7 1 0 -1 0 0 0 0 0 0 0 0 0 20 0 1 0 5 0 0 0";
        let p = parse_stat(odd).unwrap();
        assert_eq!(
            (p.pid, p.comm.as_str(), p.state, p.ppid),
            (7, "a) b (c)", 'Z', 1)
        );
    }

    #[test]
    fn this_process_is_alive() {
        assert!(alive(std::process::id() as i32));
        assert!(all().iter().any(|p| p.pid == std::process::id() as i32));
    }
}
