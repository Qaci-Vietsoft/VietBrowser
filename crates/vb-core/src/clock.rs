//! Time sources. Every time-based rule of the core (visit flushing, the recovery limit,
//! frecency) reads time through [`Clock`], so tests drive it with [`ManualClock`] and never sleep.

use std::cell::Cell;
use std::rc::Rc;
use std::time::{Instant, SystemTime, UNIX_EPOCH};

/// A source of time for the browser thread.
pub trait Clock {
    /// Milliseconds on a monotonic clock with an arbitrary origin (deadlines and time windows).
    fn monotonic_ms(&self) -> u64;
    /// Wall-clock milliseconds since the Unix epoch (stored timestamps, frecency age).
    fn unix_ms(&self) -> i64;
}

/// The real clocks.
#[derive(Debug, Clone, Copy)]
pub struct SystemClock {
    start: Instant,
}

impl SystemClock {
    /// A clock whose monotonic origin is now.
    pub fn new() -> Self {
        SystemClock {
            start: Instant::now(),
        }
    }
}

impl Default for SystemClock {
    fn default() -> Self {
        Self::new()
    }
}

impl Clock for SystemClock {
    fn monotonic_ms(&self) -> u64 {
        u64::try_from(self.start.elapsed().as_millis()).unwrap_or(u64::MAX)
    }

    fn unix_ms(&self) -> i64 {
        SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_or(0, |d| i64::try_from(d.as_millis()).unwrap_or(i64::MAX))
    }
}

/// A clock that moves only when told to. Clones share the same time, so a test keeps one clone
/// and hands another to the browser.
#[derive(Debug, Clone)]
pub struct ManualClock {
    now: Rc<Cell<(u64, i64)>>,
}

impl ManualClock {
    /// A clock at monotonic 0 and the given wall-clock time.
    pub fn new(unix_ms: i64) -> Self {
        ManualClock {
            now: Rc::new(Cell::new((0, unix_ms))),
        }
    }

    /// Moves both clocks forward.
    pub fn advance(&self, ms: u64) {
        let (mono, unix) = self.now.get();
        self.now.set((
            mono + ms,
            unix.saturating_add(i64::try_from(ms).unwrap_or(i64::MAX)),
        ));
    }

    /// Sets the wall clock only (the monotonic clock never goes back).
    pub fn set_unix_ms(&self, unix_ms: i64) {
        let (mono, _) = self.now.get();
        self.now.set((mono, unix_ms));
    }
}

impl Clock for ManualClock {
    fn monotonic_ms(&self) -> u64 {
        self.now.get().0
    }

    fn unix_ms(&self) -> i64 {
        self.now.get().1
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn manual_clock_clones_share_time() {
        let a = ManualClock::new(1_000);
        let b = a.clone();
        a.advance(250);
        assert_eq!((b.monotonic_ms(), b.unix_ms()), (250, 1_250));
        b.set_unix_ms(5);
        assert_eq!((a.monotonic_ms(), a.unix_ms()), (250, 5));
    }

    #[test]
    fn system_clock_is_monotonic() {
        let c = SystemClock::new();
        let first = c.monotonic_ms();
        assert!(c.monotonic_ms() >= first);
        assert!(c.unix_ms() > 1_600_000_000_000);
    }
}
