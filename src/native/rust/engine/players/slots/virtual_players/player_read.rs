//! X4's one player: the universe's player, or the no-universe player global.
use x4::data::universe;
use x4::{Address, image};

use super::c_api;

/// The player object on `base_at` (vpl_player_of): NULL when a read fails or there is none.
pub fn player_of(base_at: Address) -> Address {
    let Some(instance) = c_api::sample_address(image::address_in(base_at, universe::global::INSTANCE.rva))
    else {
        return Address::NULL;
    };
    let at = if instance.is_null() {
        image::address_in(base_at, universe::global::NONE_PLAYER.rva)
    } else {
        instance.offset(universe::PLAYER.offset)
    };
    c_api::sample_address(at).unwrap_or(Address::NULL)
}
