//! Which ship a slot on foot stands in, and whether it may sit at its controls or a post there, as X4 decides for
//! its own player: its seat's ship, another ship of its own faction nobody else holds, or none.
use core::ffi::CStr;

use x4::Address;
use x4::data::component;
use x4::guard::{self, Filter};

use super::c_api;
use super::state::STATE;
use super::types::{ANCESTOR_DEPTH, LAST_SLOT};
use super::{read_object, read_pointer};

/// The ship `c` is or is in, at most 32 up; null none or on a fault (pfslot_ship_of).
pub fn ship_of(mut c: Address) -> Address {
    for _ in 0..ANCESTOR_DEPTH {
        if c.is_null() {
            break;
        }
        let Some(vtable) = read_object(c) else {
            return Address::NULL;
        };
        let class = component::proposed::CLASS_SHIP as i32;
        let is = guard::catch(Filter::AccessViolation, || {
            c_api::class_test(vtable, component::slot::IS_CLASS.offset(), c, class)
        });
        match is {
            Err(_) => return Address::NULL,
            Ok(true) => return c,
            Ok(false) => {}
        }
        let Some(parent) = read_pointer(c.offset(component::PARENT.offset)) else {
            return Address::NULL;
        };
        c = parent;
    }
    Address::NULL
}

/// The other ship slot k stands in: null for its seat's ship, a ship its seat's ship is under, or none
/// (pfslot_ship_here).
pub fn ship_here(k: u32) -> Address {
    let here = ship_of(c_api::slot_at(k));
    let seat_ship = c_api::slot_ship(k);
    if here.is_null() || here == seat_ship || c_api::under(seat_ship, here) != 0 {
        return Address::NULL;
    }
    here
}

/// Where player 1 is: what its Player is under; inside this client's presentation scope that pointer is the room
/// slot k stands in, so player 1's own, kept aside by the scope, is read there (pfslot_p1_place).
pub fn p1_place() -> Address {
    let p1 = c_api::p1_player();
    if p1.is_null() {
        return Address::NULL;
    }
    if c_api::present_open() != 0 {
        return c_api::present_parent_saved();
    }
    read_pointer(p1.offset(component::PARENT.offset)).unwrap_or(Address::NULL)
}

/// The ship's runtime ID, read guarded; None unreadable.
fn runtime_id(ship: Address) -> Option<u64> {
    ship.offset(component::RUNTIME_ID.offset).read::<u64>()
}

/// The ship is alive by its lifecycle byte (0), read guarded.
fn alive(ship: Address) -> bool {
    ship.offset(component::LIFECYCLE).read::<u8>() == Some(0)
}

/// One faction owns both ships: a test's answer as it gives it, else X4's owners (pfslot_owner_test or
/// uitrade_owner, called as C calls it).
fn same_owner(ship: Address, seat_ship: Address) -> i32 {
    if STATE.owner_test.get().is_some() {
        return c_api::owner_test(ship, seat_ship);
    }
    let owner = c_api::trade_owner(ship);
    i32::from(!owner.is_null() && c_api::trade_owner(ship) == c_api::trade_owner(seat_ship))
}

/// Why slot k may not sit down at that ship's controls: None it may, else the term the click's row names
/// (pfslot_sit_term).
pub fn sit_term(k: u32, ship: Address) -> Option<&'static CStr> {
    let seat_ship = c_api::slot_ship(k);
    let id = if ship.is_null() || seat_ship.is_null() { None } else { runtime_id(ship) };
    let Some(id) = id.filter(|id| *id != 0) else {
        return Some(c"no_ship");
    };
    if !alive(ship) {
        return Some(c"dying");
    }
    let entry = read_object(ship).and_then(|vtable| read_pointer(c_api::take_entry(vtable)));
    if entry != Some(c_api::take_function()) {
        return Some(c"take");
    }
    if same_owner(ship, seat_ship) == 0 {
        return Some(c"owner");
    }
    let mut j = 1;
    while j <= c_api::slot_count() && j <= LAST_SLOT {
        if j != k {
            if c_api::pilot_resolved(j) != 0 && c_api::pilot_runtime(j) == id {
                return Some(c"slot_ship");
            }
            if j >= 2 && c_api::slot_ship(j) == ship {
                return Some(c"slot_seat");
            }
        }
        j += 1;
    }
    if c_api::under(p1_place(), ship) != 0 {
        return Some(c"p1_aboard");
    }
    None
}

/// Slot k may sit at that ship's controls (pfslot_may_sit).
pub fn may_sit(k: u32, ship: Address) -> bool {
    sit_term(k, ship).is_none()
}

/// Slot k may sit at a secondary post of that ship: another live ship of its own faction (in coop, another player's);
/// a test's answer as it gives it (pfslot_may_post).
pub fn may_post(k: u32, ship: Address) -> i32 {
    let seat_ship = c_api::slot_ship(k);
    if ship.is_null() || seat_ship.is_null() || ship == seat_ship {
        return 0;
    }
    match runtime_id(ship) {
        Some(id) if id != 0 => {}
        _ => return 0,
    }
    if !alive(ship) {
        return 0;
    }
    same_owner(ship, seat_ship)
}
