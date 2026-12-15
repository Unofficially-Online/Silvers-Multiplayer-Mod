//! Slot one's suit, seat and walking transitions that leave the player alive.
use x4::c::flag;
use x4::data::{component, player_controller, space_suit};
use x4::guard::{Filter, catch};
use x4::{Address, CText, image};

use super::c_api::{self, PilotSlot};
use super::pins_verify::event;
use super::state::STATE;
use super::types::DeathSlot;
use super::{dying, suit_launch, x4_needs};

/// A recent seat change permits vehicle adoption through the last tick of this window.
pub const WINDOW: u64 = 1800;

/// Record the latest permitted adoption tick.
pub fn allow(tick: u64) {
    c_api::allow_set(tick.wrapping_add(WINDOW));
}

/// An armed player without a current ship may always adopt a seat.
pub fn allowed(tick: u64, ship: *const u8) -> bool {
    c_api::armed() != 0 && (ship.is_null() || (c_api::allow_until() != 0 && tick <= c_api::allow_until()))
}

/// Read the class table before testing whether an image is present.
fn suited(ship: Address) -> bool {
    let Some(table) = ship.read::<Address>() else {
        return false;
    };
    let base = c_api::native_base();
    !base.is_null() && table == image::address_in(base, space_suit::global::SPACESUIT_VTABLE.rva)
}

/// Only a nonzero, readable runtime ID can identify a new ship.
fn identity(ship: Address) -> Option<u64> {
    if ship.is_null() {
        return None;
    }
    ship.offset(component::RUNTIME_ID.offset).read::<u64>().filter(|&id| id != 0)
}

/// The ship and identity X4's controller has already acquired.
fn controlled(controller: Address) -> Option<(Address, u64)> {
    if controller.is_null() {
        return None;
    }
    let ship = controller.offset(player_controller::proposed::CONTROLLED.offset).read()?;
    Some((ship, identity(ship)?))
}

/// Adopt an already controlled ship and start the diagnostic watch when it is a suit.
pub fn adopt(tick: u64, controller: Address) -> bool {
    let slot = c_api::pilot(1);
    let Some((ship, id)) = controlled(controller) else {
        c_api::vehicle_why(CText::of(c"vehicle_controller"));
        return false;
    };
    dying::end_fire(slot, 1);
    c_api::renew(slot, id);
    if c_api::resolve(slot) == 0 || c_api::pilot_object(slot) != ship {
        c_api::vehicle_why(CText::of(c"vehicle_unresolved"));
        return false;
    }
    c_api::native_pair(controller, ship);
    c_api::vehicle_live(c_api::death_record(1));
    c_api::vehicle_suit(flag(suited(ship)));
    c_api::allow_set(0);
    c_api::adopts_add();
    event(if c_api::in_suit() != 0 { CText::of(c"suit1") } else { CText::of(c"seat1") }, 1);
    if c_api::in_suit() != 0 {
        suit_launch::start(1, ship, tick);
    }
    true
}

/// Find the first ship starting at the component itself, stopping immediately on a class fault.
pub fn ship_from(mut at: Address) -> Option<Address> {
    for _ in 0..32 {
        if at.is_null() {
            return None;
        }
        let table = at.read::<Address>().filter(|p| !p.is_null())?;
        if catch(Filter::AccessViolation, || x4_needs::is_ship(at, table)).ok()? {
            return Some(at);
        }
        at = at.offset(component::PARENT.offset).read()?;
    }
    None
}

/// The test override also handles a null player. Otherwise start at the player's parent.
pub fn around(player: Address) -> Address {
    if c_api::around_test() != 0 {
        return c_api::around_ship(player);
    }
    if player.is_null() {
        return Address::NULL;
    }
    player.offset(component::PARENT.offset).read().and_then(ship_from).unwrap_or(Address::NULL)
}

/// The lookup falls back from the test player to slot one and then to pilot native.
fn player() -> Address {
    let test = STATE.vehicle_player_test.get();
    if !test.is_null() {
        return test;
    }
    let first = c_api::first_player();
    if first.is_null() { c_api::native_player() } else { first }
}

/// Only lifecycle zero denotes a live player or ship.
fn live(object: Address) -> bool {
    !object.is_null() && object.offset(component::LIFECYCLE).read::<u8>() == Some(0)
}

/// Resolve the ship around a walking player, rolling back only the runtime and seen fields on failure.
pub fn aboard(slot: *mut PilotSlot, death: *mut DeathSlot) -> bool {
    let player = player();
    if c_api::is_lost(death) == 0 || c_api::is_dead(slot) != 0 || c_api::in_suit() != 0 || !live(player) {
        return false;
    }
    let ship = around(player);
    let Some(id) = identity(ship) else {
        return false;
    };
    if !live(ship) || suited(ship) {
        return false;
    }
    let previous = c_api::vehicle_id(slot);
    c_api::vehicle_renew(slot, id);
    if c_api::resolve(slot) == 0 || c_api::pilot_object(slot) != ship {
        c_api::vehicle_revert(slot, previous);
        return false;
    }
    c_api::uncontrolled(ship);
    c_api::vehicle_live(death);
    c_api::aboards_add();
    c_api::aboard_set(0);
    event(CText::of(c"aboard1"), 1);
    true
}

/// A surviving player who left a suit walks on, possibly already aboard another ship.
pub fn left(slot: *mut PilotSlot, death: *mut DeathSlot, tick: u64, controller: *const u8) -> bool {
    if c_api::in_suit() == 0
        || c_api::is_dead(slot) != 0
        || c_api::is_lost(death) != 0
        || (!controller.is_null() && !dying::dying(slot))
        || !live(player())
    {
        return false;
    }
    c_api::vehicle_suit(0);
    c_api::lefts_add();
    dying::end_fire(slot, 1);
    c_api::vehicle_lost(death);
    c_api::uncontrolled(Address::NULL);
    if c_api::foot_armed() != 0 {
        c_api::walk_from(tick);
    }
    event(CText::of(c"left1"), 1);
    c_api::aboard_set(tick.wrapping_add(WINDOW));
    aboard(slot, death);
    true
}
