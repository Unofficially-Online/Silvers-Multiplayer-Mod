//! Whose room it is (prat_holder): the seated slot 2..N whose player has the room among its ancestors.
use x4::{Address, data};

use super::c_api::{self, PLAYER_SLOTS};

/// How many parents up from a player its room is looked for (ours).
pub const DEPTH: u32 = 32;

/// Slot k has a seated player someone sits at in this tick; its player (NULL otherwise).
pub fn seated_player(k: u32) -> Address {
    let player = c_api::slot_player(k);
    if player.is_null() || !c_api::slot_seated(k) || !c_api::slot_someone(k) { Address::NULL } else { player }
}

/// A component's parent (None when unreadable).
pub fn parent_of(component: Address) -> Option<Address> {
    component.offset(data::component::PARENT.offset).read::<Address>()
}

/// Read the simulation parent even if the presentation scope opens or closes during the read.
pub fn first_parent() -> Address {
    let player = c_api::player_one();
    if c_api::first() == 0 || player.is_null() {
        return Address::NULL;
    }
    let before = c_api::swapped() != 0;
    let Some(parent) = parent_of(player) else { return Address::NULL };
    if before || c_api::swapped() != 0 { c_api::saved_parent() } else { parent }
}

/// The live ancestor chain, bounded even on a cycle, stops at the first unreadable parent.
fn chain_has(mut at: Address, room: Address) -> bool {
    for _ in 0..DEPTH {
        if at.is_null() {
            break;
        }
        if at == room {
            return true;
        }
        let Some(parent) = parent_of(at) else { break };
        at = parent;
    }
    false
}

/// Return the first holder of this room. Player one takes precedence in a shared room.
pub fn holder(room: Address) -> u32 {
    if room.is_null() {
        return 0;
    }
    if chain_has(first_parent(), room) {
        return 1;
    }
    for k in 2..=PLAYER_SLOTS as u32 {
        let player = seated_player(k);
        if !player.is_null() && parent_of(player).is_some_and(|at| chain_has(at, room)) {
            return k;
        }
    }
    0
}
