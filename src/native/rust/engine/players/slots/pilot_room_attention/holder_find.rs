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

/// The seated slot 2..N whose player has `room` among its ancestors, 0 none.
pub fn holder(room: Address) -> u32 {
    if room.is_null() {
        return 0;
    }
    for k in 2..=PLAYER_SLOTS as u32 {
        let player = seated_player(k);
        if player.is_null() {
            continue;
        }
        let Some(mut at) = parent_of(player) else { continue };
        let mut depth = 0;
        while !at.is_null() && depth < DEPTH {
            if at == room {
                return k;
            }
            match parent_of(at) {
                Some(parent) => at = parent,
                None => break,
            }
            depth += 1;
        }
    }
    0
}
