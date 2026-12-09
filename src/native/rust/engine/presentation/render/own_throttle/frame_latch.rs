//! The probe's frame, once per admitted tick: the tick's game time, the held controls before and after it, the bank
//! it left, the model's learning, the HUD's latest call's slope and confirmations, and the row when one is due.
use x4::CText;

use super::bank_read::bank_get;
use super::c_api;
use super::clock_read::now;
use super::confirmations_count::confirm;
use super::model_latch::{key_held, learn};
use super::records_read::held_at;
use super::slope_latch::learn_slope;
use super::state::STATE;
use super::types::{Bank, CHANNELS};

/// Learns from tick `t`; `write_row` writes the row when one is due and answers its length; 0 when none, -1 refused
/// with `why` (othr_frame).
pub fn frame(t: u64, why: &mut CText, write_row: impl FnOnce(&Bank, i32, u64) -> i32) -> i32 {
    *why = CText::of(c"-");
    if !STATE.arming.armed.is_set() {
        *why = CText::of(c"not_armed");
        return -1;
    }
    if t == 0 || (STATE.counts.frames.get() != 0 && t <= STATE.model.prev_tick.get()) {
        *why = CText::of(c"tick");
        return -1;
    }
    let k = STATE.arming.slot.get();
    let now = now();
    let last_now = STATE.shown.last_now_s.get();
    if now > 0.0
        && last_now > 0.0
        && now > last_now
        && STATE.counts.frames.get() != 0
        && t == STATE.model.prev_tick.get().wrapping_add(1)
    {
        STATE.shown.dt_s.set(now - last_now);
    }
    STATE.shown.last_now_s.set(now);
    let before = held_at(k, t - 1);
    let after = held_at(k, t);
    let mut b = Bank::ZEROED;
    let readable = bank_get(k, &mut b);
    if readable && c_api::pilot_slot_present(k, t) != 0 {
        learn(k, t, &b, &before, &after);
        STATE.model.prev.set(b);
        STATE.model.prev_valid.set(1);
    } else {
        STATE.model.prev_valid.set(0);
    }
    STATE.model.prev_tick.set(t);
    STATE.model.held.set(after);
    STATE.model.held_tick.set(t);
    let h = STATE.shown.last.get().tick; // the HUD's latest call: T before this frame, T-1 after it
    if h != 0 && h > STATE.model.seen_tick.get() && h.wrapping_add(1) >= t {
        learn_slope(k, h);
        for ch in 0..CHANNELS {
            confirm(ch, k, h);
        }
        STATE.model.seen_tick.set(h);
    }
    STATE.counts.frames.bump();
    // C also computes whether the bank moved (no reads, no writes) and never uses it: left out.
    let key = key_held(&after);
    let rows = STATE.arming.rows.get();
    let mut n = 0;
    if rows != 0 && t.is_multiple_of(u64::from(rows)) && readable {
        n = write_row(&b, key, t);
        if n > 0 {
            STATE.counts.rows_written.bump();
        }
    }
    n
}
