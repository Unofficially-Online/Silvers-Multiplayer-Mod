//! gate.ship_sound_rng(mode): before the first admitted frame, on the MoveWorker: the pins, the counters cleared,
//! the seven slots swapped to the wrapper (all or none).
use x4::{CText, Ordering};

use super::c_api;
use super::pins_verify::pins;
use super::slots_restore::unswap;
use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_SPLIT, SLOT_OFFSET, VTABLES};

/// 1 armed in `mode`; an armed module answers whether a session runs in that mode (C: ss_arm).
pub fn arm(mode: i32) -> bool {
    if STATE.installed.get() != 0 {
        return x4::gate::active() && mode == STATE.mode.get();
    }
    if (mode != MODE_SPLIT && mode != MODE_OBSERVE)
        || !x4::gate::active()
        || (x4::gate::boot_mode() != 0 && x4::gate::boot_phase() != 0)
        || x4::gate::tick() != 0
        || !x4::gate::on_frame_thread()
    {
        return false;
    }
    if !pins() {
        STATE.stage.set(CText::of(c"pins"));
        return false;
    }
    // C's chained assignment stores from the right
    for counter in [
        &STATE.failures,
        &STATE.counter,
        &STATE.foreign,
        &STATE.unknown,
        &STATE.draws,
        &STATE.drew,
        &STATE.calls,
    ] {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.tick.set(u64::MAX);
    STATE.frame_draws.set(0);
    STATE.frame_drew.set(0);
    STATE.frame_calls.set(0);
    STATE.mode.set(mode);
    STATE.active.swap(1, Ordering::SeqCst);
    STATE.installed.set(1);
    for (class, vtable) in VTABLES.iter().enumerate() {
        if !c_api::swap_in(vtable + SLOT_OFFSET as u32) {
            STATE.active.swap(0, Ordering::SeqCst);
            unswap();
            STATE.installed.set(0);
            STATE.stage.set(CText::of(c"slot"));
            return false;
        }
        let mut swapped = STATE.swapped.get();
        swapped[class] = 1;
        STATE.swapped.set(swapped);
    }
    STATE.restored.set(0);
    STATE.stage.set(CText::of(c"armed"));
    true
}
