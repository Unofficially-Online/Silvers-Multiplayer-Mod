//! HUD zone: the HUD of a player 2..N marks and targets the objects around that player, not player 1.
//! X4's HUD scanners hold the zone of X4's player, player 1 on every PC, so player k had no target boxes; each UI
//! frame in client k's own scope a scanner holding another zone is rescanned to slot k's zone.
//! Turn on: native_gate_pilot_present_hud_zone (on by default; needs native_gate_pilot_present).
//! Kept in C (c_kept.h, c_shared.h): X4's event handlers in the scanner vtables and their state.
//! History: docs/native/history/pilot_hud_zone.md
mod c_api;
mod lua_export;
mod manager_read;
mod pins_verify;
mod scanners_apply;
mod scanners_find;
mod state;
mod status_write;
mod types;

use x4::Ordering;

use state::STATE;

/// Zeroes the pass's counters and results and the event handlers' counters, deferred bits and forced pass
/// (phz_reset, at the first arming).
pub fn reset() {
    for counter in
        [&STATE.passes, &STATE.rescans, &STATE.faults, &STATE.other, &STATE.nozone, &STATE.unreadable]
    {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.last_scanners.set(0);
    STATE.last_from.set(0);
    STATE.last_to.set(0);
    c_api::event_counts_clear();
    c_api::deferred_clear();
}
