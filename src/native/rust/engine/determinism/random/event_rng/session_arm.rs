//! Arming, the tick check and the stop.
use x4::data::{container, random};
use x4::{CText, Ordering, OwnCells, gate, os};

use super::c_api;
use super::state::STATE;
use super::types::Mode;

/// The two X4 functions that step the word with the generator the step count assumes are still X4's
/// (C's event_rng_pins: Random::FloatRange, then the trade-offer reschedule).
pub fn pins_verify() -> bool {
    x4::pin_ok(&random::proposed::pin::FLOAT_RANGE_WHOLE)
        && x4::pin_ok(&container::proposed::function::RESCHEDULE_TRADE_OFFERS_UPDATE)
}

/// Every counter back to 0 (C's event_rng_reset; the window and the stage stay).
pub fn counters_reset() {
    let counts = &STATE.counts;
    for cell in [
        &counts.calls,
        &counts.keyed,
        &counts.local,
        &counts.drawn,
        &counts.draws,
        &counts.unknown,
        &counts.boot,
        &counts.boot_keyed,
    ] {
        cell.set(0);
    }
    for cell in [
        &counts.trade,
        &counts.trade_drawn,
        &counts.trade_draws,
        &counts.keyset,
        &counts.drawset,
        &counts.unreadable,
    ] {
        cell.set(0);
    }
    // C's plain stores to its volatile counters (a mov, not an interlocked exchange).
    STATE.foreign.store(0, Ordering::Relaxed);
    STATE.failures.store(0, Ordering::Relaxed);
    STATE.unwound.store(0, Ordering::Relaxed);
    STATE.depth.set(0);
    STATE.max_depth.set(0);
    STATE.rows.store(0, Ordering::Relaxed);
}

/// Arm in `mode` (C's event_rng_arm): before the first admitted frame, on the UI thread, after event_order armed.
pub fn arm(mode: Mode, order_installed: bool) -> bool {
    if STATE.armed.load(Ordering::SeqCst) != 0 {
        return gate::active() && STATE.mode.get() == mode;
    }
    if mode != Mode::OBSERVE && mode != Mode::KEY {
        STATE.stage.set(CText::of(c"mode"));
        return false;
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || os::thread_id() != gate::frame_thread()
    {
        return false;
    }
    if !c_api::world_identity_installed() || !order_installed {
        STATE.stage.set(CText::of(c"needs"));
        return false;
    }
    if !pins_verify() {
        STATE.stage.set(CText::of(c"pins"));
        return false;
    }
    if STATE.ring.get().is_none() {
        STATE.ring.set(OwnCells::allocate());
        crate::diagnostics::mem_count::buffer(&STATE.ring);
    }
    if STATE.ring.get().is_none() {
        STATE.stage.set(CText::of(c"ring"));
        return false;
    }
    counters_reset();
    STATE.mode.set(mode);
    STATE.stage.set(CText::of(c"armed"));
    STATE.armed.swap(1, Ordering::SeqCst);
    true
}

/// The main thread's tick check: false stops the gate (151) on any failure or when event_order's redirect is gone.
pub fn check(order_owned: bool) -> bool {
    if STATE.armed.load(Ordering::SeqCst) == 0 {
        return true;
    }
    if !order_owned {
        STATE.stage.set(CText::of(c"order"));
        return false;
    }
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        if STATE.stage.get().bytes().expect("event_rng_stage") == b"armed" {
            STATE.stage.set(CText::of(c"failure"));
        }
        return false;
    }
    true
}

/// Disarm at the gate's stop.
pub fn stop() {
    STATE.armed.swap(0, Ordering::SeqCst);
}
