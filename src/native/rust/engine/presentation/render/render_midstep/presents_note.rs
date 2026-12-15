//! Presents and the adaptive rule's notes on the main thread (C's presents.h without the pure rules and the row),
//! and the configuration, the failure note and the stride's phases (C's state.h).
use x4::{CText, Ordering};

use super::c_api;
use super::fits_check::{bin_of, unit_next};
use super::state::STATE;
use super::types::{PERIOD_TICKS, PHASES, Pacing, Present, RATE_MAX, RATE_MIN};

/// C's rmid_phases: native_gate_pass_stride 2..4 keeps that many phases apart, else one.
pub fn phases() -> u32 {
    let stride = c_api::mt_stride();
    if stride > 1 && stride <= PHASES { stride } else { 1 }
}

/// C's rmid_fail: the first reason kept, stage "failed", counted; false.
pub fn fail(why: CText) -> bool {
    if STATE.why.get().is(c"-") {
        STATE.why.set(why);
    }
    STATE.stage.set(CText::of(c"failed"));
    STATE.failed.set(1);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// C's rmid_configure (gate.render_midstep): before the start (after gate.render_frames); afterwards the same value.
pub fn configure(on: i32, started: bool) -> bool {
    if on != 0 && on != 1 {
        return false;
    }
    if started {
        return STATE.armed.get() == on;
    }
    if on != 0 && c_api::rf_fps() == 0 {
        return false;
    }
    STATE.armed.set(on);
    STATE.stage.set(CText::of(if on != 0 { c"armed" } else { c"off" }));
    true
}

/// C's rmid_interval_note: one present interval into both histograms and their sums (under the present lock).
pub fn interval_note(us: u64) {
    let bin = bin_of(us);
    STATE.hist.bump_at(bin);
    STATE.hist_win.bump_at(bin);
    STATE.interval_n.bump();
    STATE.interval_win_n.bump();
    STATE.interval_sum_us.set(STATE.interval_sum_us.get().wrapping_add(us));
    STATE.interval_win_sum_us.set(STATE.interval_win_sum_us.get().wrapping_add(us));
    if us > STATE.interval_max_us.get() {
        STATE.interval_max_us.set(us);
    }
    if us > STATE.interval_win_max_us.get() {
        STATE.interval_win_max_us.set(us);
    }
}

/// C's rmid_present_mark: the end of a present (a step frame's FrameTick, a render-only frame's, a midstep's draw).
pub fn present_mark(kind: i32) {
    if !(0..=2).contains(&kind) {
        return;
    }
    let now = c_api::qpc();
    STATE.present_lock.with_exclusive(|| {
        STATE.presents.bump_at(kind as usize);
        STATE.win_frames.bump();
        let last = STATE.last_present.get();
        if last != 0 {
            interval_note(c_api::rf_us(now.wrapping_sub(last)));
        }
        STATE.last_present.set(now);
    });
    if c_api::walking() != 0 {
        let hz = c_api::tick_hz();
        let step = if hz != 0 { c_api::rf_freq() / i64::from(hz) } else { 0 };
        let is_step = i32::from(kind == Present::STEP.value());
        let from = if is_step != 0 {
            STATE.step_start.get()
        } else if kind == Present::MID.value() {
            c_api::present_due()
        } else {
            0
        };
        let delta = now.wrapping_sub(from);
        if step > 0 && from > 0 && now >= from && delta < step {
            let was = c_api::walk_lag(is_step);
            let lag = if was != 0 { was.wrapping_add(delta.wrapping_sub(was) / 8) } else { delta };
            c_api::walk_lag_set(is_step, lag);
        }
        if is_step != 0 {
            c_api::walk_mark(now);
        }
    }
    c_api::rpace_present(i32::from(kind == Present::MID.value()), now);
    crate::perf::picture::presented();
}

/// C's rmid_busy_note: one step's own busy time (its period without the idle holds) and its moving mean (1/4).
pub fn busy_note(period_us: u64, pace_us: u64, wait_us: u64, mid_us: u64) {
    let idle = pace_us.wrapping_add(wait_us).wrapping_add(mid_us);
    let busy = period_us.saturating_sub(idle);
    let was = c_api::busy_mean_us() as u64;
    STATE.busy_us.store(busy as i64, Ordering::SeqCst);
    c_api::set_busy_mean_us(
        (if was != 0 { was.wrapping_mul(3).wrapping_add(busy) / 4 } else { busy }) as i64,
    );
    STATE.busy_notes.bump();
}

/// C's rmid_window_note: one step period into the last second's window; its mean published from RATE_MIN periods.
pub fn window_note(period_us: u64, hz: u32) {
    let size = if hz < RATE_MAX { hz } else { RATE_MAX };
    if size == 0 {
        return;
    }
    if size != STATE.window_size.get() {
        STATE.window_n.set(0);
        STATE.window_at.set(0);
        STATE.window_sum_us.set(0);
        STATE.window_size.set(size);
    }
    let at = STATE.window_at.get() as usize;
    if STATE.window_n.get() == size {
        STATE.window_sum_us.set(STATE.window_sum_us.get().wrapping_sub(STATE.window.at(at)));
    } else {
        STATE.window_n.set(STATE.window_n.get() + 1);
    }
    STATE.window.set_at(at, period_us);
    STATE.window_sum_us.set(STATE.window_sum_us.get().wrapping_add(period_us));
    STATE.window_at.set((STATE.window_at.get() + 1) % size);
    let n = STATE.window_n.get();
    c_api::set_window_mean_us(if n >= RATE_MIN {
        (STATE.window_sum_us.get() / u64::from(n)) as i64
    } else {
        0
    });
}

/// C's rmid_step_begin: the step's FrameTick is about to run (main thread, gate_step, after the pace hold).
pub fn step_begin(at: i64) {
    STATE.step_start.set(at);
    let phases = phases();
    let ended = (STATE.step_index.get() % u64::from(phases)) as usize;
    STATE.step_index.bump();
    STATE.present_lock.with_exclusive(|| STATE.win_steps.bump());
    let mid_us = STATE.step_mid_us.swap(0, Ordering::SeqCst) as u64;
    STATE.last_mid_us.set(mid_us);
    let last = STATE.last_step_start.get();
    if last != 0 {
        let period = at.wrapping_sub(last);
        let us = c_api::rf_us(period);
        STATE.step_period_sum_us.set(STATE.step_period_sum_us.get().wrapping_add(us));
        STATE.step_period_n.bump();
        if us > STATE.step_period_max_us.get() {
            STATE.step_period_max_us.set(us);
        }
        // a stall (a pause, a load, a join) is not a period: up to twice the tick ('classic')
        let hz = c_api::tick_hz();
        let tick = if hz != 0 { c_api::rf_freq() / i64::from(hz) } else { 0 };
        let was = c_api::period();
        let limit = if c_api::rf_pacing() == Pacing::CLASSIC.value() { 2 } else { PERIOD_TICKS as i64 };
        if tick > 0 && period > 0 && period < limit.wrapping_mul(tick) {
            c_api::set_period(if was != 0 { was.wrapping_mul(15).wrapping_add(period) / 16 } else { period });
            if phases > 1 {
                let p = c_api::period_ph(ended);
                c_api::set_period_ph(
                    ended,
                    if p != 0 { p.wrapping_mul(3).wrapping_add(period) / 4 } else { period },
                );
                c_api::set_unit_ph(ended, unit_next(c_api::unit_ph(ended), period, tick));
            } else {
                c_api::set_unit(unit_next(c_api::unit(), period, tick));
            }
            window_note(us, hz);
            busy_note(us, c_api::pace_us(), c_api::ft_wait(), mid_us);
        }
    }
    if phases > 1 {
        let index = STATE.step_index.get();
        let now = (index % u64::from(phases)) as usize;
        let next = (index.wrapping_add(1) % u64::from(phases)) as usize;
        if c_api::unit_ph(now) > 0 {
            c_api::set_unit(c_api::unit_ph(now));
        }
        c_api::set_period_cur(c_api::period_ph(now));
        c_api::set_unit_gap(c_api::unit_ph(next));
    } else {
        c_api::set_period_cur(0);
        c_api::set_unit_gap(0);
    }
    STATE.last_step_start.set(at);
}
