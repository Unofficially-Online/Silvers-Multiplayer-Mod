//! The adaptive rule and the pure arithmetic of presents.h (C's rmid_fits, rmid_fits_paced, rmid_pacing_for,
//! rmid_unit_next, rmid_percentile): whether the midstep picture is drawn, the display unit's next value, a
//! histogram's percentile.
use super::types::{
    BEHIND_PCT, BIN_US, BINS, COST_US, FRONT_PCT, MARGIN_US, PERIOD_TICKS, Pacing, SLACK_PCT, STALL_PCT,
};

/// Why the rule drew or skipped the picture (C's `*why` texts); `Unchanged` where C leaves `*why` alone.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Why {
    /// The rule named no reason.
    Unchanged,
    /// "behind": the session's last second is slower than the tick.
    Behind,
    /// "budget": the step's own work alone is over the stall share.
    Budget,
    /// "frames": drawn while behind ('frames').
    Frames,
    /// "slack": the own work and the midstep fit in the session's period ('even').
    Slack,
    /// "front": the window in front draws it ('front').
    Front,
}

impl Why {
    /// C's text of the reason (None for Unchanged).
    pub fn text(self) -> Option<&'static core::ffi::CStr> {
        match self {
            Why::Unchanged => None,
            Why::Behind => Some(c"behind"),
            Why::Budget => Some(c"budget"),
            Why::Frames => Some(c"frames"),
            Why::Slack => Some(c"slack"),
            Why::Front => Some(c"front"),
        }
    }
}

/// The last second's mean step period is more than BEHIND_PCT slower than the tick.
fn behind(tick_us: u64, window_mean_us: u64) -> bool {
    window_mean_us != 0 && window_mean_us.wrapping_mul(100 - BEHIND_PCT) > tick_us.wrapping_mul(100)
}

/// C's rmid_fits: true when the picture is drawn; no tick or no data: drawn.
pub fn fits(busy_us: u64, tick_us: u64, window_mean_us: u64) -> (bool, Why) {
    if tick_us == 0 {
        return (true, Why::Unchanged);
    }
    if behind(tick_us, window_mean_us) {
        return (false, Why::Behind);
    }
    if busy_us.wrapping_mul(100) > tick_us.wrapping_mul(STALL_PCT) {
        return (false, Why::Budget);
    }
    (true, Why::Unchanged)
}

/// C's rmid_fits_paced: `fits` under the pacing ('classic' and a session not behind: `fits` itself).
pub fn fits_paced(
    busy_us: u64,
    tick_us: u64,
    window_mean_us: u64,
    mid_us: u64,
    pacing: Pacing,
) -> (bool, Why) {
    if pacing == Pacing::CLASSIC || tick_us == 0 {
        return fits(busy_us, tick_us, window_mean_us);
    }
    if !behind(tick_us, window_mean_us) {
        return fits(busy_us, tick_us, window_mean_us);
    }
    if pacing == Pacing::FRAMES {
        if busy_us > tick_us.wrapping_mul(PERIOD_TICKS) {
            return (false, Why::Budget);
        }
        return (true, Why::Frames);
    }
    let cost = if mid_us != 0 { mid_us } else { COST_US };
    if busy_us != 0
        && busy_us.wrapping_add(cost).wrapping_add(MARGIN_US).wrapping_mul(100)
            <= window_mean_us.wrapping_mul(SLACK_PCT)
    {
        return (true, Why::Slack);
    }
    if pacing == Pacing::FRONT
        && busy_us != 0
        && busy_us <= tick_us.wrapping_mul(PERIOD_TICKS)
        && cost.wrapping_mul(100) <= window_mean_us.wrapping_mul(FRONT_PCT)
    {
        return (true, Why::Front);
    }
    (false, Why::Behind)
}

/// C's rmid_pacing_for: with 'front', a window not in front goes by 'classic'.
pub fn pacing_for(pacing: Pacing, focused: bool) -> Pacing {
    if pacing == Pacing::FRONT && !focused { Pacing::CLASSIC } else { pacing }
}

/// C's rmid_unit_next: the display unit after one more step period, a moving mean (1/4) never under the tick.
pub fn unit_next(was: i64, period: i64, tick: i64) -> i64 {
    if tick <= 0 || period <= 0 {
        return was;
    }
    let period = if period < tick { tick } else { period };
    if was > 0 { was.wrapping_mul(3).wrapping_add(period) / 4 } else { period }
}

/// C's rmid_percentile: the upper edge of the bin where `per_mille` of the `n` intervals are reached.
pub fn percentile(bin: impl Fn(usize) -> u64, n: u64, per_mille: u32) -> u64 {
    if n == 0 {
        return 0;
    }
    let want = n.wrapping_mul(u64::from(per_mille)).wrapping_add(999) / 1000;
    let mut seen: u64 = 0;
    for i in 0..=BINS {
        seen = seen.wrapping_add(bin(i));
        if seen >= want {
            return (i as u64 + 1) * BIN_US;
        }
    }
    (BINS as u64 + 1) * BIN_US
}

/// C's bin of an interval: `(unsigned)(us / RMID_BIN_US)`, capped at BINS.
pub fn bin_of(us: u64) -> usize {
    let bin = (us / BIN_US) as u32;
    if bin as usize > BINS { BINS } else { bin as usize }
}
