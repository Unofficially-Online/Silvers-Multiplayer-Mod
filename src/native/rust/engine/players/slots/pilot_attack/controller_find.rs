//! Whose shot: X4's rule for the object a player controls, the universe player, and the slot whose player
//! controls a ship. The same answer on every client.
use x4::{Address, Component, data, image};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;
use super::types::{CONTROLLED_LIMIT, TREE_DEPTH};

/// The player controls something by its own vfunc (with 0: yes); false when its vtable or the entry is unreadable
/// or NULL (the first step of patk_controlled).
fn controls_something(player: Address) -> bool {
    let Some(vtable) = player.read::<Address>() else { return false };
    if vtable.is_null() {
        return false;
    }
    let entry = vtable.offset(data::player::slot::CONTROLS_VSLOT.offset()).read::<Address>();
    match entry.and_then(|entry| entry.as_c_fn::<c_api::ControlsFn>()) {
        Some(controls) => c_api::call_controls(controls, player, 0) != 0,
        None => false,
    }
}

/// The first entry of the player's controlled-object list; None when the list or an entry is unreadable or the
/// list is not sane (patk_controlled's list step).
fn first_controlled(player: Address) -> Option<Address> {
    let mut at = player.offset(data::player::CONTROLLED_OBJECTS).read::<Address>()?;
    let end = player.offset(data::player::CONTROLLED_OBJECTS_END).read::<Address>()?;
    if at.is_null() || end < at || (end.value() - at.value()) / size_of::<Address>() > CONTROLLED_LIMIT {
        return None;
    }
    let mut first = Address::NULL;
    while at < end && first.is_null() {
        first = at.read::<Address>()?;
        at = at.offset(size_of::<Address>());
    }
    Some(first)
}

/// X4's rule: the player's controlled ship (the first controllable up its tree that is its list's first entry),
/// or NULL (patk_controlled).
pub fn controlled(player: Address) -> Address {
    if player.is_null() || !controls_something(player) {
        return Address::NULL;
    }
    let Some(first) = first_controlled(player) else { return Address::NULL };
    if first.is_null() {
        return Address::NULL;
    }
    let Some(mut component) = player.offset(data::component::PARENT.offset).read::<Address>() else {
        return Address::NULL;
    };
    for _ in 0..TREE_DEPTH {
        if component.is_null() {
            break;
        }
        let Some(is_class) = component.component().and_then(Component::is_class_fn) else {
            return Address::NULL;
        };
        let class = data::controllable::proposed::CLASS_CONTROLLABLE as i32;
        if c_api::call_is_class(is_class, component, class) != 0 {
            return if component == first { component } else { Address::NULL };
        }
        match component.offset(data::component::PARENT.offset).read::<Address>() {
            Some(parent) if parent != component => component = parent,
            _ => return Address::NULL,
        }
    }
    Address::NULL
}

/// The universe player (a test's stand-in when set), NULL when the universe or its player is unreadable
/// (patk_singleton).
fn singleton() -> Address {
    if let Some(test) = STATE.tests.singleton.get() {
        return c_api::call_singleton(test);
    }
    match image::read_global::<Address>(&data::universe::global::INSTANCE) {
        Some(universe) if !universe.is_null() => {
            universe.offset(data::universe::PLAYER.offset).read::<Address>().unwrap_or(Address::NULL)
        }
        _ => Address::NULL,
    }
}

/// Slot 1's player: the canonical one the slot module latched, else the universe player outside every scope
/// (patk_player1).
pub fn player1() -> Address {
    let p1 = c_api::p1();
    if !p1.is_null() {
        p1
    } else if c_api::scope_slot() != 0 {
        Address::NULL
    } else {
        singleton()
    }
}

/// The slot (1..N) whose player controls `ship` by X4's rule, else 0 (patk_slot_of_ship).
pub fn slot_of_ship(ship: Address) -> u32 {
    if ship.is_null() {
        return 0;
    }
    let p1 = player1();
    if !p1.is_null() && controlled(p1) == ship {
        return 1;
    }
    for slot in 2..=PLAYER_SLOTS as u32 {
        let player = c_api::slot_player(slot);
        if !player.is_null() && controlled(player) == ship {
            return slot;
        }
    }
    0
}

/// The runtime ID of the ship slot `slot`'s player controls, 0 none or unreadable (patk_ship_runtime).
pub fn ship_runtime(slot: u32) -> u64 {
    let player = c_api::slot_player(slot);
    let ship = if player.is_null() { Address::NULL } else { controlled(player) };
    if ship.is_null() {
        return 0;
    }
    ship.offset(data::component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0)
}
