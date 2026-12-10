//! The decision's question at 0x520172: the player an AttackedComponentEvent is posted on.
use x4::{Address, Ordering};

use super::c_api;
use super::controller_find::{player1, slot_of_ship};
use super::state::STATE;

/// The player the attack is posted on: X4's own answer when its player controls the shooter, else the player of
/// the slot whose ship shot; NULL for the attacked-by path (patk_attacker).
pub fn attacker(shooter: Address, controlled: Address, player: Address) -> Address {
    if !player.is_null() && shooter == controlled {
        STATE.counts.own.fetch_add(1, Ordering::SeqCst);
        return player; // X4's own answer
    }
    let slot = if player.is_null() { 0 } else { slot_of_ship(shooter) };
    let slot_player = match slot {
        0 => Address::NULL,
        1 => player1(),
        _ => c_api::slot_player(slot),
    };
    if !slot_player.is_null() && slot_player != player {
        STATE.counts.slot[slot as usize].fetch_add(1, Ordering::SeqCst);
        return slot_player;
    }
    STATE.counts.group.fetch_add(1, Ordering::SeqCst);
    Address::NULL
}
