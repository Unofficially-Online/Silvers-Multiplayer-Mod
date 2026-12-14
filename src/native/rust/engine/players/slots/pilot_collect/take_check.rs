//! X4's own tests of a deployable's handler before the take, as a player would meet them (pkup_check): a
//! diagnosis for the row's collect_diag (0: all pass; the take then asks only for room in the hold). Pure reads and
//! getters.
use x4::{Address, data, image};

use super::c_api;
use super::types::OwnerFn;

/// Mask bit: the deployable's no-take byte is set (or unreadable).
const FAILS_FLAG: u32 = 1;
/// Mask bit: its owner is not the player faction.
const FAILS_OWNER: u32 = 2;
/// Mask bit: the player's occupied ship is not the toucher.
const FAILS_OCCUPIED: u32 = 4;

/// The no-take byte reads 0.
fn flag_clear(object: Address) -> bool {
    matches!(object.offset(data::deployable::proposed::NO_TAKE_FLAG).read::<u8>(), Some(0))
}

/// Its owner (vtable slot 708, called) is the player faction (X4's global), every read guarded as C's.
fn owned_by_player_faction(object: Address) -> bool {
    let Some(vtable) = object.read::<Address>() else { return false };
    if vtable.is_null() {
        return false;
    }
    let faction_cell = image::address_in(c_api::image_base(), data::faction::global::PLAYER_FACTION.rva);
    let Some(faction) = faction_cell.read::<Address>() else { return false };
    let Some(owner) = vtable.offset(data::component::slot::OWNER.offset()).read::<Address>() else {
        return false;
    };
    let Some(owner) = owner.as_c_fn::<OwnerFn>() else { return false };
    Address::new(owner(object.as_c().cast_const().cast()) as usize) == faction
}

/// The mask of X4's tests that fail for `player` touching `object` with `toucher`.
pub fn fails(object: Address, toucher: Address, player: Address) -> u32 {
    let mut mask = 0;
    if !flag_clear(object) {
        mask |= FAILS_FLAG;
    }
    if !owned_by_player_faction(object) {
        mask |= FAILS_OWNER;
    }
    if player.is_null() || !c_api::occupied_set() || c_api::occupied_of(player) != toucher {
        mask |= FAILS_OCCUPIED;
    }
    mask
}
