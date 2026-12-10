//! Pilot predict's rows (status.h): the per-tick row, the status row and one slot's raw sample, each a chain of
//! C's snprintf pieces (a cut row answers 0).
use x4::Row;
use x4::math::sqrt;

use super::c_api;
use super::state::STATE;
use super::types::{AXES, BUCKETS, RECORD_BYTES, RING, Slot, Stat, kind, mode};

/// The kinds' names in the status row.
const KIND_NAMES: [&str; kind::KINDS] = ["model", "dead", "none", "display"];
/// The significant digits of the rows' errors (%.4g).
const ERROR_DIGITS: i32 = 4;
/// The significant digits of the raw rates and the view deviation (%.6g).
const RATE_DIGITS: i32 = 6;
/// The hex digits of a float's bits (%08x).
const FLOAT_HEX_DIGITS: i32 = 8;

/// predict_mean: the statistic's mean (0 without values).
fn mean(s: &Stat) -> f64 {
    if s.n != 0 { s.sum / s.n as f64 } else { 0.0 }
}

/// predict_rms: the statistic's root mean square (0 without values).
fn rms(s: &Stat) -> f64 {
    if s.n != 0 { sqrt(s.sq / s.n as f64) } else { 0.0 }
}

/// Every enabled slot below pilot_slot_count with its number (1..N), while the row fits (C's loop guard).
fn each_enabled(row: &mut Row<'_>, mut body: impl FnMut(&mut Row<'_>, u32, &Slot)) {
    let mut i = 0;
    while fits_c(row) && i < c_api::slot_count() {
        STATE.slots.with_mut(|slots| {
            let p = &slots[i as usize];
            if p.enabled != 0 {
                body(row, i + 1, p);
            }
        });
        i += 1;
    }
}

/// predict_row: the last model error and the running means per enabled slot (metres / radians).
pub fn row(row: &mut Row<'_>) -> i32 {
    row.append_text("tick=").append_u64(STATE.last_tick.get());
    row.append_text(" horizon=").append_uint(STATE.horizon.get());
    each_enabled(row, |row, slot, p| {
        row.append_text(" s").append_uint(slot).append_char(b'=');
        row.append_general(p.last_pos, ERROR_DIGITS).append_char(b'/');
        row.append_general(p.last_ang, ERROR_DIGITS).append_char(b'/');
        for k in [kind::MODEL, kind::DEAD, kind::NONE, kind::DISPLAY] {
            row.append_general(mean(&p.pos[k]), ERROR_DIGITS).append_char(b'/');
        }
        row.append_u64(p.checked);
    });
    row.end()
}

/// The mode's name in the status row.
fn mode_name() -> &'static str {
    match STATE.mode.get() {
        mode::OBSERVE => "observe",
        mode::PRESENT => "present",
        _ => "off",
    }
}

/// predict_status: totals, slot 10's and the camera's counts, then per enabled slot its counts, the view check,
/// the error statistics per kind, the model's histogram and the fitted model per axis.
pub fn status(row: &mut Row<'_>) -> i32 {
    let present = c_api::present_counts();
    row.append_text("mode=").append_text(mode_name());
    row.append_text(" armed=").append_int(STATE.armed.get());
    row.append_text(" horizon=").append_uint(STATE.horizon.get());
    row.append_text(" tau_ms=").append_uint(STATE.tau_ms.get());
    row.append_text(" frames=").append_u64(STATE.frames.get());
    row.append_text(" tick=").append_u64(STATE.last_tick.get());
    row.append_text(" stage=").append_ctext(STATE.stage.get());
    row.append_text(" failures=").append_i64(STATE.failures.load(x4::Ordering::Relaxed));
    row.append_text(" present_calls=").append_u64(present.calls);
    row.append_text(" present_applied=").append_u64(present.applied);
    row.append_text(" present_restored=").append_u64(present.restored);
    row.append_text(" present_foreign=").append_u64(present.foreign);
    row.append_text(" present_stale=").append_u64(present.stale);
    row.append_text(" present_refused=").append_u64(present.refused);
    row.append_text(" present_failures=").append_i64(present.failures);
    row.append_text(" camera_samples=").append_u64(STATE.camera.samples.get());
    row.append_text(" camera_on_ship=").append_u64(STATE.camera.on_ship.get());
    row.append_text(" camera_cached=").append_u64(STATE.camera.cached.get());
    row.append_text(" camera_unreadable=").append_u64(STATE.camera.unreadable.get());
    each_enabled(row, slot_status);
    row.end()
}

/// One enabled slot's part of the status row (C's pieces, each only while the row fits).
fn slot_status(row: &mut Row<'_>, slot: u32, p: &Slot) {
    row.append_text(" s").append_uint(slot).append_char(b':');
    row.append_text(" samples=").append_u64(p.samples);
    row.append_text(" checked=").append_u64(p.checked);
    row.append_text(" skipped=").append_u64(p.skipped);
    row.append_text(" predictions=").append_u64(p.predictions);
    row.append_text(" bad_reads=").append_u64(p.bad_reads);
    row.append_text(" frame_changes=").append_u64(p.frame_changes);
    row.append_text(" resets=").append_u64(p.resets);
    row.append_text(" undriven=").append_u64(p.undriven);
    row.append_text(" missing=").append_u64(p.missing_records);
    row.append_text(" snaps=").append_u64(p.snaps);
    row.append_text(" flips=").append_u64(p.model.flips);
    if !fits_c(row) {
        return;
    }
    row.append_text(" view_ok=").append_u64(p.view_ok);
    row.append_text(" view_mismatch=").append_u64(p.view_mismatch);
    row.append_text(" view_shared=").append_u64(p.view_shared);
    row.append_text(" view_missing=").append_u64(p.view_missing);
    row.append_text(" view_parent=").append_u64(p.view_parent);
    row.append_text(" view_deviation=").append_general(p.view_deviation, RATE_DIGITS);
    row.append_text(" present_bounds=").append_u64(p.present_bounds);
    for (k, name) in KIND_NAMES.iter().enumerate() {
        if !fits_c(row) {
            return;
        }
        row.append_char(b' ').append_text(name).append_char(b'=');
        row.append_general(mean(&p.pos[k]), ERROR_DIGITS).append_char(b'/');
        row.append_general(rms(&p.pos[k]), ERROR_DIGITS).append_char(b'/');
        row.append_general(p.pos[k].max, ERROR_DIGITS).append_char(b',');
        row.append_general(mean(&p.ang[k]), ERROR_DIGITS).append_char(b'/');
        row.append_general(rms(&p.ang[k]), ERROR_DIGITS).append_char(b'/');
        row.append_general(p.ang[k].max, ERROR_DIGITS);
    }
    if !fits_c(row) {
        return;
    }
    row.append_text(" hist=");
    for b in 0..BUCKETS {
        if !fits_c(row) {
            return;
        }
        if b != 0 {
            row.append_char(b',');
        }
        row.append_u64(p.pos[kind::MODEL].bucket[b]);
    }
    for a in 0..AXES {
        if !fits_c(row) {
            return;
        }
        row.append_text(" a").append_uint(a as u32).append_char(b'=');
        row.append_int(p.model.sign[a]).append_char(b'/');
        row.append_general(p.model.gain[a], ERROR_DIGITS).append_char(b'/');
        row.append_general(p.model.up[a] / c_api::tick_dt(), ERROR_DIGITS).append_char(b'/');
        row.append_general(p.model.down[a] / c_api::tick_dt(), ERROR_DIGITS).append_char(b'/');
        row.append_u64(p.model.samples[a]).append_char(b'/');
        row.append_u64(p.model.refused[a]);
    }
}

/// C's `n > 0 && (size_t)n < capacity` between two snprintf pieces.
fn fits_c(row: &Row<'_>) -> bool {
    row.fits() && !row.is_empty()
}

/// predict_raw: slot `slot`'s (1..N) last sample for offline fitting (pose and velocity bits, rates, record);
/// 0 with the buffer untouched when the slot is not enabled or has no valid sample of that tick.
pub fn raw(slot: u32, row: &mut Row<'_>, capacity: usize) -> i32 {
    if STATE.armed.get() == 0 || slot < 1 || slot > c_api::slot_count() {
        return 0;
    }
    let last_tick = STATE.last_tick.get();
    let Some(e) = STATE.slots.with_mut(|slots| {
        let p = &slots[slot as usize - 1];
        let e = &p.ring[(last_tick % RING as u64) as usize];
        (p.enabled != 0 && e.tick == last_tick && e.valid != 0).then_some(*e)
    }) else {
        return 0;
    };
    row.append_text("slot=").append_uint(slot);
    row.append_text(" tick=").append_u64(e.tick);
    row.append_text(" driven=").append_uint(e.driven);
    row.append_text(" rates=").append_uint(e.rates_valid);
    row.append_text(" pose=");
    let mut values = [0.0; 12];
    values[..3].copy_from_slice(&e.sim.p);
    values[3..].copy_from_slice(&e.sim.r);
    for (i, value) in values.iter().enumerate() {
        if !fits_c(row) {
            break;
        }
        if i != 0 {
            row.append_char(b',');
        }
        row.append_hex_digits((*value as f32).to_bits(), FLOAT_HEX_DIGITS);
    }
    if fits_c(row) {
        row.append_text(" rates=");
    }
    for (i, rate) in e.rates.iter().enumerate() {
        if !fits_c(row) {
            break;
        }
        if i != 0 {
            row.append_char(b',');
        }
        row.append_general(*rate, RATE_DIGITS);
    }
    if fits_c(row) {
        row.append_text(" native=");
    }
    for (i, native) in e.native.iter().enumerate() {
        if !fits_c(row) {
            break;
        }
        if i != 0 {
            row.append_char(b',');
        }
        row.append_hex_digits(native.to_bits(), FLOAT_HEX_DIGITS);
    }
    if fits_c(row) {
        row.append_text(" record=");
    }
    if fits_c(row) && row.len() + 2 * RECORD_BYTES < capacity {
        row.write_part(|rest| c_api::record_hex(slot - 1, rest));
    }
    if fits_c(row) {
        STATE.raw_rows.bump();
    }
    row.end()
}
