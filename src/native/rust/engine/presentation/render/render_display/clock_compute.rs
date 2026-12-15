//! Convert measured step periods and presentation deadlines into a fractional step.
use x4::{float, math};

use super::state::bump;
use super::{c_api as c, types};

/// Classic pacing always uses one simulation tick.
pub const CLASSIC: i32 = 0;
/// Maximum number of ticks to spread a slow step over.
pub const PERIOD_TICKS: i64 = 8;
/// Aim half a step beyond the current simulation time.
pub const TARGET: f64 = 0.5;
/// Correction applied to the steady clock's origin.
pub const GAIN: f64 = 0.02;
/// Fraction of remaining error taken by the smooth clock.
pub const SMOOTH_GAIN: f64 = 0.04;

/// Convert a Lua mode name with a length-sensitive byte comparison.
pub fn mode(text: &[u8]) -> i32 {
    match text {
        b"gap" => types::GAP,
        b"steady" => types::STEADY,
        b"smooth" => types::SMOOTH,
        b"auto" => types::AUTO,
        b"best" => types::BEST,
        _ => -1,
    }
}

/// Starting a new clock invalidates the previous history only before a session begins.
pub fn arm(mode: i32, started: bool) -> bool {
    if !matches!(mode, types::GAP | types::STEADY | types::SMOOTH | types::AUTO | types::BEST) {
        return false;
    }
    if started {
        return c::clock_mode.get() == mode;
    }
    c::clock_mode.set(mode);
    c::clock_valid.set(0);
    c::pace_lock();
    super::best_clock::reset();
    c::pace_unlock();
    true
}

/// The configured simulation tick in performance-counter units.
pub fn tick() -> i64 {
    if c::tick_hz() == 0 { 0 } else { c::freq() / i64::from(c::tick_hz()) }
}

/// Stretch only a period more than two percent longer than one tick.
pub fn unit_of(step: i64, measured: i64) -> i64 {
    if c::pacing() == CLASSIC || step <= 0 || measured <= step.wrapping_add(step / 50) {
        step
    } else {
        measured.min(PERIOD_TICKS.wrapping_mul(step))
    }
}

/// The moving mean from the midstep scheduler.
pub fn unit(step: i64) -> i64 {
    unit_of(step, c::measured_unit())
}

/// Prefer the next step's phase when separate periods are available.
pub fn unit_gap(step: i64) -> i64 {
    let gap = c::measured_gap();
    if gap > 0 { unit_of(step, gap) } else { unit(step) }
}

/// Fraction of the current render gap completed when this picture will be shown.
pub fn offset() -> f64 {
    let step = tick();
    if step <= 0 {
        return 0.0;
    }
    let duration = unit_gap(step);
    let elapsed = c::estimate_present().wrapping_sub(c::gap_first());
    (elapsed as f64 / duration as f64).clamp(0.0, 1.0)
}

/// The smooth estimate also considers the pace deadline when a render gap cannot fit.
pub fn present(smooth: bool) -> i64 {
    if c::mid_open() != 0 {
        return c::mid_present();
    }
    if c::render_frame.get() != 0 {
        return c::estimate_present();
    }
    let now = c::qpc();
    let due = if smooth && c::tick_hz() != 0 { c::peek(now, c::freq(), c::tick_hz()) } else { 0 };
    let next = c::last_start().wrapping_add(c::interval()).max(now);
    if smooth && due > now && next.wrapping_add(c::estimate()) > due { due } else { next }
}

/// Both continuous clocks can resume a history up to four steps old.
fn continuous(n: u64) -> bool {
    c::clock_valid.get() != 0 && n >= c::clock_n.get() && n <= c::clock_n.get().wrapping_add(4)
}

/// Keep a steady origin and slowly slew it toward the target.
pub fn steady(present: i64, n: u64, step: i64) -> f64 {
    if step <= 0 {
        return 0.0;
    }
    let mut s = TARGET;
    if continuous(n) {
        s = present.wrapping_sub(c::clock_base.get()) as f64 / step as f64 - n as f64;
        let error = math::fabs(s - TARGET);
        if error.is_nan() || error > 2.0 {
            c::clock_valid.set(0);
        }
    } else {
        c::clock_valid.set(0);
    }
    if c::clock_valid.get() == 0 {
        let elapsed = float::to_i64_c((n as f64 + TARGET) * step as f64);
        c::clock_base.set(present.wrapping_sub(elapsed));
        s = TARGET;
        c::clock_valid.set(1);
        bump(&c::clock_resets);
    } else {
        let delta = float::to_i64_c(GAIN * (s - TARGET) * step as f64);
        c::clock_base.set(c::clock_base.get().wrapping_add(delta));
    }
    c::clock_n.set(n);
    s.clamp(0.0, 1.0)
}

/// Use only a strictly increasing presentation and an error of at most two steps.
fn continued(present: i64, n: u64, unit: i64) -> Option<f64> {
    if !continuous(n) {
        return None;
    }
    let d = c::smooth_d.get()
        + if present > c::smooth_p.get() {
            present.wrapping_sub(c::smooth_p.get()) as f64 / unit as f64
        } else {
            0.0
        };
    let error = n as f64 + TARGET - d;
    if math::fabs(error) <= 2.0 { Some(d + SMOOTH_GAIN * error) } else { None }
}

/// Follow a plausible measured period, restarting at the target after a discontinuity.
pub fn smooth(present: i64, n: u64, step: i64, period: i64) -> f64 {
    if step <= 0 {
        return 0.0;
    }
    let unit = if period > step / 2 && period < step.wrapping_mul(4) { period } else { step };
    let history = continued(present, n, unit);
    let d = history.unwrap_or_else(|| {
        c::clock_valid.set(1);
        bump(&c::clock_resets);
        n as f64 + TARGET
    });
    let s = (d - n as f64).clamp(0.0, 1.0);
    c::smooth_d.set(n as f64 + s);
    if history.is_none() || present > c::smooth_p.get() {
        c::smooth_p.set(present);
    }
    c::clock_n.set(n);
    s
}

/// Enter smooth mode above 105 percent of the tick, leave it below 102 percent.
pub fn behind(mean: u64, hz: u32) -> i32 {
    let tick_us = u64::from(1_000_000u32.checked_div(hz).unwrap_or(0));
    let was = c::auto_behind.get();
    if tick_us == 0 || mean == 0 {
        if was != 0 {
            bump(&c::auto_switches);
        }
        c::auto_behind.set(0);
        return 0;
    }
    if was == 0 && mean.wrapping_mul(100) > tick_us * 105 {
        c::auto_behind.set(1);
    } else if was != 0 && mean.wrapping_mul(100) < tick_us * 102 {
        c::auto_behind.set(0);
    }
    if was != c::auto_behind.get() {
        bump(&c::auto_switches);
    }
    c::auto_behind.get()
}

/// Keep smooth time at the picture actually drawn while the gap clock is in use.
pub fn follow(present: i64, n: u64, s: f64) {
    c::smooth_d.set(n as f64 + s);
    c::clock_n.set(n);
    c::clock_valid.set(1);
    if present > c::smooth_p.get() {
        c::smooth_p.set(present);
    }
}

/// Compare two consecutive drawn times to their real presentation interval.
pub fn judder(present: i64, n: u64, s: f64, step: i64) {
    let d = n as f64 + s;
    if step > 0
        && c::judder_valid.get() != 0
        && n >= c::judder_last_n.get()
        && n <= c::judder_last_n.get().wrapping_add(2)
        && present > c::judder_last_p.get()
    {
        let advance = d - c::judder_last_d.get();
        let j = advance - present.wrapping_sub(c::judder_last_p.get()) as f64 / step as f64;
        bump(&c::judder_n);
        c::judder_sum2.set(c::judder_sum2.get() + j * j);
        if math::fabs(j) > c::judder_max.get() {
            c::judder_max.set(math::fabs(j));
        }
        if advance < 0.05 {
            bump(&c::judder_stalls);
        } else if advance > 0.95 {
            bump(&c::judder_skips);
        }
    }
    c::judder_valid.set(i32::from(step > 0));
    c::judder_last_d.set(d);
    c::judder_last_p.set(present);
    c::judder_last_n.set(n);
}
