//! Pair the move worker's draw times with presentations on the main thread.
use x4::float;

use super::state::bump;
use super::types::{BINS, GAP_MS, KINDS, MID, Pace, QUEUE};
use super::{c_api as c, clock_compute};

/// An invalid kind has no calibration.
pub fn late(kind: i32) -> i64 {
    if (0..KINDS).contains(&kind) { c::late_read(kind) } else { 0 }
}

/// Advance the shared queue under its original SRW lock.
fn pop() {
    c::queue_head.set((c::queue_head.get() + 1) % QUEUE);
    c::queue_count.set(c::queue_count.get() - 1);
}

/// Discard the oldest unpaired draw if this draw would fill a seventeenth slot.
pub fn drawn(d: f64, kind: i32, estimate: i64, times: Option<[f64; 2]>) {
    c::pace_lock();
    if c::queue_count.get() == QUEUE {
        pop();
        bump(&c::overflow);
    }
    let index = (c::queue_head.get() + c::queue_count.get()) % QUEUE;
    let pending = c::pending(index);
    pending.d.set(d);
    pending.est.set(estimate);
    pending.kind.set(kind);
    pending.has_alt.set(i32::from(times.is_some()));
    pending.alt.store(times.unwrap_or_default());
    pending.tick.set(c::issued());
    c::walk_open(index, kind);
    c::queue_count.set(c::queue_count.get() + 1);
    c::pace_unlock();
}

/// Each bin covers 1/32 of a step. Unordered and nonpositive samples go into bin zero.
pub fn bin(x: f64) -> usize {
    if x.is_nan() || x <= 0.0 {
        return 0;
    }
    let scaled = x * 32.0;
    if scaled >= BINS as f64 { BINS } else { float::to_u32_c(scaled) as usize }
}

/// Record both the drawn advance and the advance per real step.
pub fn add(stat: &Pace, advance: f64, interval: f64) {
    stat.n.bump();
    stat.sum_a.set(stat.sum_a.get() + advance);
    stat.sum_a2.set(stat.sum_a2.get() + advance * advance);
    stat.sum_i.set(stat.sum_i.get() + interval);
    let diff = advance - interval;
    stat.sum_j2.set(stat.sum_j2.get() + diff * diff);
    if advance < 0.05 {
        stat.stalls.bump();
    }
    stat.hist_a.bump_at(bin(advance));
    stat.hist_r.bump_at(bin(if interval > 0.0 { advance / interval } else { 0.0 }));
}

/// Take the first estimate directly, then apply one eighth of the measured lateness change.
fn calibrate(kind: i32, estimate: i64, now: i64) {
    let late = if estimate != 0 { now.wrapping_sub(estimate) } else { i64::MAX };
    if late != i64::MAX && late < c::freq() / 10 && late > -c::freq() / 10 {
        let was = c::late_read(kind);
        let value =
            if c::take_late_count(kind) != 0 { was.wrapping_add(late.wrapping_sub(was) / 8) } else { late };
        c::late_exchange(kind, value);
    }
}

/// Drop draws of the wrong kind until a matching presentation is found.
fn paired(mid: bool, now: i64) -> Option<(f64, u32, Option<[f64; 2]>)> {
    while c::queue_count.get() != 0 {
        let index = c::queue_head.get();
        let pending = c::pending(index);
        let (d, estimate, kind) = (pending.d.get(), pending.est.get(), pending.kind.get());
        let times = (pending.has_alt.get() != 0).then(|| pending.alt.load());
        pop();
        if (kind == MID) == mid {
            calibrate(kind, estimate, now);
            return Some((d, index, times));
        }
        bump(&c::dropped);
    }
    None
}

/// Only positive intervals count. Keep the original comparison behaviour for an unordered advance.
fn record(d: f64, now: i64, step: i64) {
    if c::have_last.get() != 0 && now > c::last_p.get() {
        let interval = now.wrapping_sub(c::last_p.get()) as f64 / step as f64;
        let advance = d - c::last_d.get();
        let elapsed = now.wrapping_sub(c::last_p.get()).wrapping_mul(1000);
        let jump = !advance.is_nan() && !(-0.5..=4.0).contains(&advance);
        if elapsed > GAP_MS.wrapping_mul(c::freq()) || jump {
            bump(&c::gaps);
        } else {
            add(c::run(), advance, interval);
            add(c::window(), advance, interval);
        }
    }
    c::have_last.set(1);
    c::last_d.set(d);
    c::last_p.set(now);
}

/// Take the shared lock only after a valid tick has been measured.
pub fn present(mid: bool, now: i64) {
    let step = clock_compute::tick();
    if step <= 0 {
        return;
    }
    c::pace_lock();
    if let Some((d, index, times)) = paired(mid, now) {
        record(d, now, step);
        if let Some(times) = times {
            super::best_clock::note(now, times, step);
        }
        c::walk_present(index, d, c::pending(index).tick.get(), now, step);
    } else {
        bump(&c::unpaired);
    }
    c::pace_unlock();
}
