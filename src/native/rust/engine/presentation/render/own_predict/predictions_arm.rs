//! Arming: the checks of the session's pilot, stock capture and render split, then every slot's models afresh.
use core::ffi::{c_int, c_uint};
use core::sync::atomic::Ordering;

use x4::CText;

use super::c_api::{self, PILOT_SLOTS};
use super::slot::Slot;
use super::state::STATE;
use super::types::{AXES, HORIZON_MAX, MODE_OBSERVE, MODE_PRESENT, MODE_SWAP, TAU_MAX_MS};
use super::{axes_compute, command_compute, rates_compute};

/// Why arming refuses, or None when the session may arm (C's opred_arm checks, in its order).
fn refusal(mode: c_int, others: c_int, tau_ms: c_uint, cap: c_uint) -> Option<CText> {
    if mode != MODE_OBSERVE && mode != MODE_PRESENT && mode != MODE_SWAP {
        return Some(CText::of(c"mode"));
    }
    if tau_ms > TAU_MAX_MS || !(1..=HORIZON_MAX).contains(&cap) || (others != 0 && others != 1) {
        return Some(CText::of(c"range"));
    }
    if c_api::stats_active() == 0 || c_api::stats_issued() != 0 {
        return Some(CText::of(c"after_first_tick"));
    }
    if c_api::pilot_armed() == 0 || c_api::pilot_source_is_wire() == 0 || c_api::delay() == 0 {
        return Some(CText::of(c"needs_wire_pilot"));
    }
    if c_api::native_armed() == 0 || c_api::native_mode_is_stock() == 0 || c_api::stock_capturing() == 0 {
        return Some(CText::of(c"needs_stock_capture"));
    }
    if c_api::stats_slot() < 1
        || c_api::stats_slot() > c_api::slot_count()
        || c_api::stats_slot() > PILOT_SLOTS as c_uint
        || c_api::stock_capture_slot() != c_api::stats_slot()
        || (c_api::stock_slot_mask() >> (c_api::stats_slot() - 1)) & 1 == 0
    {
        return Some(CText::of(c"own_slot_not_stock"));
    }
    if c_api::pilot_predict_armed() != 0 {
        return Some(CText::of(c"pilot_predict_armed"));
    }
    if mode != MODE_OBSERVE && (c_api::render_rng_installed() == 0 || c_api::render_rng_split() == 0) {
        return Some(CText::of(c"present_without_render_split"));
    }
    if mode != MODE_OBSERVE && (c_api::predict_pins() == 0 || c_api::display_pins() == 0) {
        return Some(CText::of(c"present_pins"));
    }
    None
}

/// Arms own predict (C's opred_arm; render_display's opred_arm_joined): armed the same way already is a yes;
/// `why` names a refusal ("-" none).
pub fn arm(mode: c_int, others: c_int, tau_ms: c_uint, cap: c_uint, why: &mut CText) -> bool {
    *why = CText::of(c"-");
    let arming = &STATE.arming;
    if arming.armed.get() != 0 {
        if mode == arming.mode.get()
            && others == arming.others.get()
            && tau_ms == arming.tau_ms.get()
            && cap == arming.cap.get()
            && c_api::stats_active() != 0
        {
            return true;
        }
        *why = CText::of(c"armed_differently");
        return false;
    }
    if let Some(refused) = refusal(mode, others, tau_ms, cap) {
        *why = refused;
        return false;
    }
    STATE.slots.with_mut(|slots| {
        for p in slots.iter_mut() {
            *p = Slot::ZERO;
        }
        let mut i: c_uint = 0;
        while i < c_api::slot_count() && (i as usize) < PILOT_SLOTS {
            let p = &mut slots[i as usize];
            p.own = c_uint::from(i + 1 == c_api::stats_slot());
            p.enabled = c_uint::from((c_api::stock_slot_mask() >> i) & 1 != 0 && (p.own != 0 || others != 0));
            command_compute::reset(&mut p.command);
            for a in 0..AXES {
                axes_compute::reset(&mut p.axis[a]);
                rates_compute::reset(&mut p.rate[a]);
            }
            i += 1;
        }
    });
    arming.mode.set(mode);
    arming.others.set(others);
    arming.tau_ms.set(tau_ms);
    arming.cap.set(cap);
    let delay = c_api::delay();
    arming.horizon.set((if delay < cap { delay } else { cap }).min(HORIZON_MAX));
    arming.last_tick.set(0);
    arming.frames.set(0);
    arming.failures.store(0, Ordering::Relaxed);
    STATE.open.count.set(0);
    c_api::open_at_clear();
    let present = &STATE.present;
    for counter in [&present.refused, &present.lost, &present.restored, &present.applied, &present.calls] {
        counter.set(0);
    }
    for counter in [&present.thread, &present.previous, &present.stale] {
        counter.set(0);
    }
    let follow = &STATE.follow;
    for counter in [&follow.outside, &follow.rdisp, &follow.eye, &follow.restored, &follow.written] {
        counter.set(0);
    }
    for counter in [&follow.replaced, &follow.cached, &follow.table, &follow.parent] {
        counter.set(0);
    }
    arming.armed.set(1);
    arming.stage.set(CText::of(c"armed"));
    true
}
