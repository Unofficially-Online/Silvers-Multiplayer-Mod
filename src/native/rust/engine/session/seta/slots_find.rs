//! Players and slots: which slot a player object is, a slot's player, who takes part in a step.
use x4::Address;

use super::c_api;
use super::c_api::PILOT_SLOTS;

/// The slot whose player this is (1: X4's own), 0 for any other player object or NULL (seta_slot_of).
pub fn slot_of(player: Address) -> u32 {
    if player.is_null() {
        return 0;
    }
    for k in 2..=PILOT_SLOTS {
        let slot_player = c_api::slot_player(k);
        if !slot_player.is_null() && slot_player == player {
            return k;
        }
    }
    let first = c_api::first_player();
    if !first.is_null() {
        return u32::from(first == player);
    }
    u32::from(c_api::native_player() == player)
}

/// Slot k's player object (slot 1: the canonical one, else X4's own), NULL for any other k (seta_player).
pub fn player_of(k: u32) -> Address {
    if k == 1 {
        let first = c_api::first_player();
        return if first.is_null() { c_api::native_player() } else { first };
    }
    if (2..=PILOT_SLOTS).contains(&k) { c_api::slot_player(k) } else { Address::new(0) }
}

/// The number of slots the session has, at most PILOT_SLOTS (seta_slot_total).
pub fn slot_total() -> u32 {
    let n = if c_api::pilot_armed() != 0 && c_api::pilot_slot_count() != 0 {
        c_api::pilot_slot_count()
    } else {
        c_api::wire_clients()
    };
    if n < PILOT_SLOTS { n } else { PILOT_SLOTS }
}

/// Slot k takes part in the step of tick t: its record applies at t, not absent, not dropped at t - delay
/// (seta_present).
pub fn is_present(k: u32, t: u64) -> bool {
    if c_api::pilot_armed() == 0 || c_api::pilot_slot_count() == 0 {
        return k >= 1 && k <= c_api::wire_clients();
    }
    k >= 1 && k <= c_api::pilot_slot_count() && c_api::pilot_slot_silent(k, t, c_api::pilot_delay()) == 0
}
