//! Compare gap and steady motion at actual presentation times.
use x4::float;

use super::state::bump;
use super::{c_api as c, clock_compute, types};

/// Weight of the latest squared error in each clock's score.
pub const WEIGHT: f64 = 1.0 / 256.0;
/// The alternate score must be strictly below this fraction of the current score.
pub const MARGIN: f64 = 0.8;
/// Minimum number of valid intervals between changes of clock.
pub const DWELL: u64 = 600;

/// Rebase steady once when switching to it, then keep both candidates running.
pub fn draw(present: i64, n: u64, step: i64, gap: f64) -> (f64, [f64; 2]) {
    if c::best_exchange_rebase(0) != 0 && step > 0 {
        let elapsed = float::to_i64_c((n as f64 + gap) * step as f64);
        c::clock_base.set(present.wrapping_sub(elapsed));
        c::clock_n.set(n);
        c::clock_valid.set(1);
    }
    let steady = clock_compute::steady(present, n, step);
    let times = [n as f64 + gap, n as f64 + steady];
    let pick = c::best_pick() != 0;
    c::count_best_frame(u32::from(pick));
    (if pick { steady } else { gap }, times)
}

/// Discard the pair if either clock jumped or its advance was unordered.
fn scores(mut ms: [f64; 2], last: [f64; 2], times: [f64; 2], interval: f64) -> Option<[f64; 2]> {
    for i in 0..2 {
        let advance = times[i] - last[i];
        if !(-0.5..=4.0).contains(&advance) {
            return None;
        }
        let error = advance - interval;
        ms[i] += WEIGHT * (error * error - ms[i]);
    }
    Some(ms)
}

/// Keep the current clock on ties, during the dwell period and inside the margin.
fn change(ms: [f64; 2], pick: usize, since: u64) -> bool {
    since >= DWELL && ms[1 - pick] < MARGIN * ms[pick]
}

/// Publish a pending rebase before publishing the new selection to the move worker.
fn update(ms: [f64; 2]) {
    c::best_ms.set(ms);
    bump(&c::best_n);
    bump(&c::best_since);
    let pick = usize::from(c::best_pick() != 0);
    if change(ms, pick, c::best_since.get()) {
        if pick == 0 {
            c::best_exchange_rebase(1);
        }
        c::best_select(i32::from(pick == 0));
        c::best_since.set(0);
        bump(&c::best_switches);
    }
}

/// A gap restarts the comparison at the current pair without erasing earlier scores.
pub fn note(now: i64, times: [f64; 2], step: i64) {
    if step > 0 && c::best_have.get() != 0 && now > c::best_last_p.get() {
        let elapsed = now.wrapping_sub(c::best_last_p.get());
        if elapsed.wrapping_mul(1000) <= types::GAP_MS.wrapping_mul(c::freq()) {
            let interval = elapsed as f64 / step as f64;
            if let Some(ms) = scores(c::best_ms.get(), c::best_last_d.get(), times, interval) {
                update(ms);
            }
        }
    }
    c::best_have.set(i32::from(step > 0));
    c::best_last_d.set(times);
    c::best_last_p.set(now);
}

/// Before arming, start with gap and clear every sample under the pacing lock.
pub fn reset() {
    c::best_select(0);
    c::best_exchange_rebase(0);
    c::best_frames.set([0; 2]);
    c::best_ms.set([0.0; 2]);
    c::best_last_d.set([0.0; 2]);
    c::best_last_p.set(0);
    c::best_have.set(0);
    c::best_since.set(0);
    c::best_switches.set(0);
    c::best_n.set(0);
}

#[cfg(test)]
mod tests {
    use super::{DWELL, MARGIN, WEIGHT, change, scores};

    /// The comparison is strict in both directions and only starts after the dwell.
    #[test]
    fn switch_thresholds() {
        assert!(!change([1.0, 0.0], 0, DWELL - 1));
        assert!(!change([1.0, MARGIN], 0, DWELL));
        assert!(change([1.0, 0.5], 0, DWELL));
        assert!(change([0.5, 1.0], 1, DWELL));
        assert!(!change([0.0; 2], 1, DWELL));
    }

    /// The endpoints are valid and an invalid second advance also discards the first.
    #[test]
    fn paired_scores() {
        let ms = scores([0.0; 2], [1.0; 2], [0.5, 5.0], 0.5);
        assert_eq!(ms, Some([WEIGHT, 12.25 * WEIGHT]));
        for invalid in [-0.51, 4.01, f64::NAN] {
            assert_eq!(scores([1.0; 2], [0.0; 2], [0.0, invalid], 1.0), None);
        }
    }
}
