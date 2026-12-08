//! Recovery limits for engine failures (engine-host "browser process failure recovery").

/// Failures tolerated within [`FAILURE_WINDOW_MS`]; one more stops automatic recovery.
pub const MAX_RECOVERED_FAILURES: usize = 3;
/// The window in which failures are counted: five minutes.
pub const FAILURE_WINDOW_MS: u64 = 5 * 60 * 1000;

/// Failure times of one engine environment.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct FailureHistory {
    times: Vec<u64>,
}

impl FailureHistory {
    /// Records a failure at `now_ms` (monotonic) and returns whether to recover from it: `false`
    /// when the environment already failed [`MAX_RECOVERED_FAILURES`] times within the last
    /// [`FAILURE_WINDOW_MS`].
    pub fn record(&mut self, now_ms: u64) -> bool {
        self.times
            .retain(|t| now_ms.saturating_sub(*t) < FAILURE_WINDOW_MS);
        let recent = self.times.len();
        self.times.push(now_ms);
        recent < MAX_RECOVERED_FAILURES
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const MIN: u64 = 60 * 1000;

    #[test]
    fn fourth_failure_within_five_minutes_stops_recovery() {
        let mut h = FailureHistory::default();
        assert!(h.record(0));
        assert!(h.record(MIN));
        assert!(h.record(2 * MIN));
        assert!(!h.record(3 * MIN));
    }

    #[test]
    fn failures_older_than_five_minutes_do_not_count() {
        let mut h = FailureHistory::default();
        for i in 0..10 {
            assert!(h.record(i * 2 * MIN + i), "failure {i}");
        }
        let mut h = FailureHistory::default();
        assert!(h.record(0));
        assert!(h.record(MIN));
        assert!(h.record(2 * MIN));
        // The first failure is exactly five minutes old: outside the window.
        assert!(h.record(5 * MIN));
    }
}
