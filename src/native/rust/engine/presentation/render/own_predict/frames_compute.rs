//! The per-tick frame on the MoveWorker (slot 6), after this tick's stock capture: every present enabled slot's
//! step; an absent slot (hot join) starts afresh at its handover.
use core::ffi::c_uint;
use core::sync::atomic::Ordering;

use x4::{Address, CText};

use super::c_api::{self, PILOT_SLOTS};
use super::state::STATE;
use super::types::RESETS;
use super::{horizons_set, slots_compute, steps_compute};

/// Keeps the previous tick's shown block of slot `i` for a render-only frame on the other bank; answers whether
/// the slot is enabled.
fn previous_keep(i: usize) -> bool {
    STATE.slots.with_mut(|slots| {
        let p = &mut slots[i];
        if p.ready != 0 {
            p.prev_floats = p.sim_floats;
            p.prev_valid = 1;
        } else {
            p.prev_valid = 0;
        }
        p.enabled != 0
    })
}

/// Slot `i` is absent: nobody steers it before its handover, so nothing to predict or present.
fn absent_set(i: usize) {
    STATE.slots.with_mut(|slots| {
        let p = &mut slots[i];
        if !p.object.is_null() {
            // Not counted: no cause of the prediction's own.
            slots_compute::reset(p, RESETS as c_uint);
        }
        p.ready = 0;
        p.object = Address::NULL;
        p.parent = Address::NULL;
    });
}

/// Once per admitted tick (C's opred_frame): every slot's step; `why` names a refusal ("-" none).
pub fn frame(tick: u64, why: &mut CText) -> bool {
    *why = CText::of(c"-");
    let arming = &STATE.arming;
    if arming.armed.get() == 0 {
        *why = CText::of(c"not_armed");
        return false;
    }
    if tick == 0 || tick <= arming.last_tick.get() || c_api::stock_frame_tick() != tick {
        *why = CText::of(c"tick");
        return false;
    }
    if STATE.open.count.get() != 0 {
        arming.failures.fetch_add(1, Ordering::SeqCst);
        arming.stage.set(CText::of(c"frame_in_render"));
        *why = CText::of(c"open");
        return false;
    }
    horizons_set::delay_follows(tick);
    let mut i: c_uint = 0;
    while i < c_api::slot_count() && (i as usize) < PILOT_SLOTS {
        let enabled = previous_keep(i as usize);
        if enabled && c_api::slot_present(i + 1, tick) == 0 {
            absent_set(i as usize);
        } else if enabled {
            steps_compute::slot_frame(i, tick);
        }
        i += 1;
    }
    arming.last_tick.set(tick);
    arming.frames.set(arming.frames.get() + 1);
    // InterlockedCompareExchange64(&failures, 0, 0) as a read; a counted failure keeps its name for the stop row.
    if arming.failures.load(Ordering::SeqCst) == 0 {
        arming.stage.set(CText::of(c"live"));
    }
    true
}
