//! X4's player's occupied ship as the weapon readers find it: the universe's player, up its parents to the first
//! of the occupiable ship class. Every read guarded, as C's hudw_load.
use x4::data::{component, universe};
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::SHIP_DEPTH;

/// The pointer at `at` (guarded); NULL when `at` is NULL or unreadable (C: hudw_load).
pub fn load(at: Address) -> Address {
    if at.is_null() {
        return Address::new(0);
    }
    Address::new(at.read::<usize>().unwrap_or(0))
}

/// The occupied ship, or NULL: none, an unreadable link, a class test missing, or a parent that is itself
/// (C: hudw_player_ship; tests: their seam).
pub fn player_ship() -> Address {
    if let Some(test) = STATE.ship_test.get() {
        return c_api::ship_of_test(test);
    }
    let universe = Address::new(image::read_global::<usize>(&universe::global::INSTANCE).unwrap_or(0));
    let player = if universe.is_null() { universe } else { load(universe.offset(universe::PLAYER.offset)) };
    let mut object = if player.is_null() { player } else { load(player.offset(component::PARENT.offset)) };
    let mut depth = 0;
    while !object.is_null() && depth < SHIP_DEPTH {
        let Some(is_class) = object.component().and_then(|found| found.is_class_fn()) else {
            return Address::new(0);
        };
        if c_api::is_class(is_class, object, component::proposed::CLASS_OCCUPIABLE_SHIP) {
            return object;
        }
        let up = load(object.offset(component::PARENT.offset));
        if up == object {
            return Address::new(0);
        }
        object = up;
        depth += 1;
    }
    Address::new(0)
}
