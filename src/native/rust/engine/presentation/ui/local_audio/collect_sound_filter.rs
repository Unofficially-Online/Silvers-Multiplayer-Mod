//! Collectable::vfunc539's two calls: X4's collect sound only on the client of the player whose ship collected;
//! before the take, the sound for this client's own seated ship (players 2..N), which X4 does not play.
use core::sync::atomic::Ordering;

use x4::{Address, gate};

use super::c_api;
use super::collect_sound_apply;
use super::state::STATE;

/// Whether X4's collect sound (for X4's player's ship: slot 1's, or the open scope's slot's) plays on this
/// client; counted (C: laud_collect_sound's decision).
pub fn keep() -> bool {
    let scope = c_api::scope_slot();
    let source = if scope != 0 { scope } else { 1 };
    if STATE.on.get() != 0 && gate::active() && source != c_api::own_slot() {
        STATE.collect_dropped.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    STATE.collect_p1.fetch_add(1, Ordering::SeqCst);
    true
}

/// Before X4's take: on a client of slot k >= 2 whose seated ship `collector` collected (and it is not X4's
/// player's ship), the collect sound (C: laud_collect_take's sound part).
pub fn before_take(collector: Address) {
    let slot = c_api::own_slot();
    if STATE.on.get() != 0
        && gate::active()
        && (2..=c_api::PLAYER_SLOTS).contains(&slot)
        && c_api::scope_slot() == 0
        && !collector.is_null()
        && c_api::slot_seated(slot)
        && !c_api::slot_player(slot).is_null()
        && c_api::slot_ship(slot) == collector
        && c_api::player_ship() != collector
    {
        STATE.collect_own.fetch_add(1, Ordering::SeqCst);
        collect_sound_apply::play();
    }
}
