//! The OWN_PREDICT row (per tick) and OWN_PREDICT_STATUS, written as C's status calls wrote them (rows.h).
use core::sync::atomic::Ordering;

use x4::{Row, math};

use super::c_api::{self, PILOT_SLOTS, PREDICT_KINDS, PREDICTOR_MODEL};
use super::slot::{Slot, Stat};
use super::state::STATE;
use super::types::{AXES, BUCKETS, CHANNELS, MODE_OBSERVE, MODE_PRESENT, MODE_SWAP, RESETS, STATES};
use super::{axes_compute, command_compute, rates_compute};

/// The reset causes' names in the status row (opred_reset_names).
const RESET_NAMES: [&str; RESETS] = ["read", "parent", "jump", "ship", "dead"];

/// The prediction kinds' names in the status row (opred_status_errors' kinds).
const KIND_NAMES: [&str; PREDICT_KINDS] = ["model", "dead", "none", "display"];

/// Reads slot `i` for `body` (no call into X4 or kept C inside).
fn slot_read<R>(i: usize, body: impl FnOnce(&Slot) -> R) -> R {
    STATE.slots.with_mut(|slots| body(&slots[i]))
}

/// The next enabled slot's index from `i` on, as C's loop asks: the row still fits, `i` below the slot count
/// (asked each turn) and PILOT_SLOTS.
fn slot_turn(row: &Row, i: usize) -> bool {
    row.fits() && i < c_api::slot_count() as usize && i < PILOT_SLOTS
}

/// The mean of a statistic; 0 when empty (opred_mean).
pub fn mean(s: &Stat) -> f64 {
    if s.n != 0 { s.sum / s.n as f64 } else { 0.0 }
}

/// The root mean square of a statistic; 0 when empty (opred_rms).
fn rms(s: &Stat) -> f64 {
    if s.n != 0 { math::sqrt(s.sq / s.n as f64) } else { 0.0 }
}

/// Bits 0..6 the ready command channels, 8..13 the ready axes (opred_ready_mask).
pub fn ready_mask(p: &Slot) -> u32 {
    let mut m = 0u32;
    for c in 0..CHANNELS {
        if command_compute::ready(&p.command, c) {
            m |= 1u32 << c;
        }
    }
    for a in 0..AXES {
        if axes_compute::ready(&p.axis[a]) {
            m |= 1u32 << (8 + a);
        }
    }
    m
}

/// The own slot's raw= part: u;v;lead;flight;held ranges;held states (hex mask);cursor;autopilot;sample
/// (opred_row_raw).
fn row_raw(row: &mut Row, p: &Slot) {
    row.key("raw");
    let mut c = 0;
    while row.fits() && c < CHANNELS + 2 * AXES {
        let v = if c < CHANNELS {
            p.raw_u[c]
        } else if c < CHANNELS + AXES {
            p.raw_v[c - CHANNELS]
        } else {
            p.raw_lead[c - CHANNELS - AXES]
        };
        if c != 0 {
            row.append_text(if c == CHANNELS || c == CHANNELS + AXES { ";" } else { "," });
        }
        row.append_general(v, 5);
        c += 1;
    }
    if !row.fits() {
        return;
    }
    let mut states = 0u32;
    for b in 0..STATES.min(32) {
        if p.held.state[b] != 0 {
            states |= 1u32 << b;
        }
    }
    row.append_text(";");
    row.append_uint(p.raw_flight);
    for r in 0..7 {
        row.append_text(if r != 0 { "," } else { ";" });
        row.append_general(f64::from(p.held.range[r]), 3);
    }
    row.append_text(";");
    row.append_hex(states);
    for c in 0..3 {
        row.append_text(if c != 0 { "," } else { ";" });
        row.append_general(f64::from(p.held.cursor[c]), 3);
    }
    row.append_text(";");
    row.append_uint(p.raw_autopilot);
    row.append_text(";");
    row.append_uint(p.raw_sample);
}

/// Per tick: sK=h_eff/model error landed this tick (m, rad; - when none)/lead now (m, rad)/snaps/missing
/// records, then the own slot's raw= part (opred_row).
pub fn row(row: &mut Row) {
    row.u64("tick", STATE.arming.last_tick.get());
    row.uint("h", STATE.arming.horizon.get());
    let mut i = 0;
    while slot_turn(row, i) {
        slot_read(i, |p| {
            if p.enabled == 0 {
                return;
            }
            row.key_indexed("s", (i + 1) as u32);
            if p.ready == 0 {
                row.append_text("-");
                return;
            }
            row.append_general(p.horizon_steps, 2);
            if p.checked_now != 0 {
                row.append_text("/");
                row.append_general(p.last_pos, 3);
                row.append_text("/");
                row.append_general(p.last_ang, 3);
            } else {
                row.append_text("/-/-");
            }
            row.append_text("/");
            row.append_general(p.lead_now_pos, 3);
            row.append_text("/");
            row.append_general(p.lead_now_ang, 3);
            row.append_text("/");
            row.append_u64(p.snaps);
            row.append_text("/");
            row.append_u64(p.missing_now);
        });
        i += 1;
    }
    let mut i = 0;
    while slot_turn(row, i) {
        let own_raw = slot_read(i, |p| {
            if p.enabled == 0 || p.own == 0 || p.raw_valid == 0 {
                return false;
            }
            row_raw(row, p);
            true
        });
        if own_raw {
            break; // one own slot
        }
        i += 1;
    }
}

/// The mode, the presentation's counts, the follow counts and the rules (opred_status_head).
fn status_head(row: &mut Row) {
    let mode = STATE.arming.mode.get();
    row.text(
        "mode",
        if mode == MODE_OBSERVE {
            "observe"
        } else if mode == MODE_PRESENT {
            "present"
        } else if mode == MODE_SWAP {
            "swap"
        } else {
            "off"
        },
    );
    row.int("armed", STATE.arming.armed.get());
    row.uint("horizon", STATE.arming.horizon.get());
    row.uint("cap", STATE.arming.cap.get());
    row.uint("delay", c_api::delay());
    row.uint("tau_ms", STATE.arming.tau_ms.get());
    row.int("others", STATE.arming.others.get());
    row.u64("frames", STATE.arming.frames.get());
    row.u64("tick", STATE.arming.last_tick.get());
    row.ctext("stage", STATE.arming.stage.get());
    row.i64("failures", STATE.arming.failures.load(Ordering::Relaxed));
    let present = &STATE.present;
    row.u64("present_calls", present.calls.get());
    row.u64("present_applied", present.applied.get());
    row.u64("present_restored", present.restored.get());
    row.u64("present_lost", present.lost.get());
    row.u64("present_refused", present.refused.get());
    row.u64("present_stale", present.stale.get());
    row.u64("present_previous", present.previous.get());
    row.u64("present_thread", present.thread.get());
    let follow = &STATE.follow;
    let counts = [
        follow.written.get(),
        follow.restored.get(),
        follow.eye.get(),
        follow.rdisp.get(),
        follow.outside.get(),
        follow.parent.get(),
        follow.table.get(),
        follow.cached.get(),
        follow.replaced.get(),
    ];
    row.key("follow");
    for (f, count) in counts.iter().enumerate() {
        if f != 0 {
            row.append_text("/");
        }
        row.append_u64(*count);
    }
    if row.fits() {
        row.int("stop_rule", STATE.stop_rule.get());
        row.int("turns_rule", STATE.turns_rule.get());
        row.int("zones_rule", STATE.zones_rule.get());
        row.int("smooth_rule", STATE.smooth_rule.get());
        row.int("ramp_rule", STATE.ramp_rule.get());
    }
    if row.fits() && present.catchup.get() != 0 {
        row.u64("present_catchup", present.catchup.get());
    }
}

/// A slot's counts ("sK: own=.. carried=.. ", ending in a space), then the own slot's frame steps and turn jerk
/// (opred_status_counts).
fn status_counts(row: &mut Row, p: &Slot, i: usize) {
    row.word("s");
    row.append_uint((i + 1) as u32);
    row.append_text(":");
    row.uint("own", p.own);
    row.u64("samples", p.samples);
    row.u64("predictions", p.predictions);
    row.u64("checked", p.checked);
    row.general("h_eff", p.horizon_steps, 2);
    row.u64("snaps", p.snaps);
    row.u64("bounded", p.bounded);
    row.u64("suspends", p.suspends);
    row.u64("missing", p.missing);
    row.u64("actions", p.actions);
    row.u64("edges", p.edges);
    row.u64("nonfinite", p.nonfinite);
    row.u64("stale", p.stale);
    row.u64("stopped", p.stopped);
    row.fixed("cap", p.cap, 0);
    row.u64("capped", p.capped);
    row.key("clear");
    row.append_u64(p.clear[0]);
    row.append_text("/");
    row.append_u64(p.clear[1]);
    row.append_text("/");
    row.append_u64(p.clear[2]);
    row.key("distrusts");
    row.append_u64(p.distrusts);
    row.append_text("/");
    row.append_u64(p.distrusted);
    row.u64("carried", p.carried);
    row.append_text(" ");
    if p.own != 0 && row.fits() {
        row.append_text("frame_steps=");
        row.append_u64(p.frame_n);
        row.append_text("/");
        row.append_u64(p.frame_still);
        row.append_text("/");
        row.append_general(if p.frame_n != 0 { p.frame_sum / p.frame_n as f64 } else { 0.0 }, 4);
        row.append_text("/");
        row.append_general(p.frame_max, 4);
        row.append_text(" frame_turn_jerk=");
        row.append_u64(p.frame_jerk_n);
        row.append_text("/");
        row.append_general(
            if p.frame_jerk_n != 0 {
                1000.0 * math::sqrt(p.frame_jerk_sq / p.frame_jerk_n as f64)
            } else {
                0.0
            },
            3,
        );
        row.append_text("/");
        row.append_general(1000.0 * p.frame_jerk_max, 3);
        row.append_text(" ");
    }
}

/// A slot's resets, its ready masks and samples, and its rate models' errors (opred_status_models).
fn status_models(row: &mut Row, p: &Slot) {
    if row.fits() {
        row.append_text("resets=");
    }
    let mut r = 0;
    while row.fits() && r < RESETS {
        if r != 0 {
            row.append_text(",");
        }
        row.append_text(RESET_NAMES[r]);
        row.append_text(":");
        row.append_u64(p.resets[r]);
        r += 1;
    }
    if row.fits() {
        row.hex_digits("ready", ready_mask(p), 4);
        row.u64("command", p.command.samples);
        row.key("axes");
        for a in 0..6 {
            if a != 0 {
                row.append_text(",");
            }
            row.append_u64(p.axis[a].samples);
        }
        row.key("refused");
        for a in 0..6 {
            if a != 0 {
                row.append_text(",");
            }
            row.append_u64(p.axis[a].refused);
        }
    }
    // rate=drawn/ready masks, rerr=per axis RMS h-step error: axis model/rate model/constant velocity
    if row.fits() {
        let mut ready = 0u32;
        for a in 0..AXES {
            if rates_compute::ready(&p.rate[a]) {
                ready |= 1u32 << a;
            }
        }
        row.key("rate");
        row.append_hex_digits(p.rate_mask, 2);
        row.append_text("/");
        row.append_hex_digits(ready, 2);
        row.key("rerr");
        let mut a = 0;
        while a < AXES && row.fits() {
            let r = &p.rate[a];
            if a != 0 {
                row.append_text(",");
            }
            // C's fmax(err, 0): err is a mean square (never -0 or NaN in practice); f64::max answers alike.
            row.append_general(math::sqrt(r.err[0].max(0.0)), 3);
            row.append_text("/");
            row.append_general(math::sqrt(r.err[1].max(0.0)), 3);
            row.append_text("/");
            row.append_general(math::sqrt(r.err[2].max(0.0)), 3);
            a += 1;
        }
    }
}

/// mean/rms/max of one statistic, C's three appends.
fn stat_three(row: &mut Row, s: &Stat) {
    row.append_general(mean(s), 4);
    row.append_text("/");
    row.append_general(rms(s), 4);
    row.append_text("/");
    row.append_general(s.max, 4);
}

/// A slot's errors per prediction kind, its lead, and the model's error histogram (opred_status_errors).
fn status_errors(row: &mut Row, p: &Slot) {
    let mut k = 0;
    while row.fits() && k < PREDICT_KINDS {
        row.key(KIND_NAMES[k]);
        stat_three(row, &p.pos[k]);
        row.append_text(",");
        stat_three(row, &p.ang[k]);
        k += 1;
    }
    if row.fits() {
        row.key("lead");
        stat_three(row, &p.lead_pos);
        row.append_text(",");
        stat_three(row, &p.lead_ang);
        row.key("hist");
    }
    let mut b = 0;
    while row.fits() && b < BUCKETS {
        if b != 0 {
            row.append_text(",");
        }
        row.append_u64(p.pos[PREDICTOR_MODEL].bucket[b]);
        b += 1;
    }
}

/// OWN_PREDICT_STATUS: the head, then every enabled slot's counts, models and errors (opred_status).
pub fn status(row: &mut Row) {
    status_head(row);
    let (mut ticks, mut changes, mut solved) = (0u64, 0u64, 0u64);
    for index in 0..PILOT_SLOTS.min(c_api::slot_count() as usize) {
        slot_read(index, |p| {
            ticks = ticks.wrapping_add(p.suit_ticks);
            changes = changes.wrapping_add(p.suit_swaps);
            solved = solved.wrapping_add(p.suit_solver);
        });
    }
    row.text("suit", super::suit_models::NAMES[STATE.suit_mode.get() as usize]);
    row.append_text("/").append_u64(ticks);
    row.append_text("/").append_u64(changes);
    row.append_text("/").append_u64(solved);
    let mut i = 0;
    while slot_turn(row, i) {
        slot_read(i, |p| {
            if p.enabled == 0 {
                return;
            }
            status_counts(row, p, i);
            status_models(row, p);
            status_errors(row, p);
        });
        i += 1;
    }
}
