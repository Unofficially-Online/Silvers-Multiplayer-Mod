//! The seat's take: in slot k's scope, a PlayerController for its ship, under C_k's vtable copy.
use x4::Address;
use x4::data::{player, player_controller};
use x4::guard::{self, Filter};

use super::c_api;
use super::{fail_with, read_object, read_pointer};

/// What a take did.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Take {
    /// Failed (the module stopped).
    Failed = 0,
    /// Taken.
    Taken = 1,
    /// The ship is held by another controller: nothing taken.
    Held = 2,
}

/// The take's start reads this client's input object for the new controller's flight control: for the take the
/// byte holds the slot's own flight control, then this client's again. The byte and its old value when changed.
fn hold_flight_flag() -> Option<(Address, u8)> {
    let object = read_object(c_api::take_input_at())?;
    let flag = c_api::take_flight_flag(object);
    let was = flag.read::<u8>()?;
    let want = u8::from(c_api::own_flight() != 0);
    if (was != 0) != (want != 0) {
        flag.store_plain(want);
        c_api::count_take_flag();
        return Some((flag, was));
    }
    None
}

/// In scope k: X4's take of slot k's ship, then its new controller under C_k's vtable copy (pfslot_take).
pub fn take(k: u32) -> Take {
    let ship = c_api::slot_ship(k);
    let entry = read_object(ship).and_then(|vtable| read_pointer(c_api::take_entry(vtable)));
    if entry != Some(c_api::take_function()) {
        fail_with(c"slot_take_vtable");
        return Take::Failed;
    }
    let take_entry = entry.unwrap_or(Address::NULL);
    if c_api::ship_held(ship) != 0 {
        return Take::Held;
    }
    let position = match c_api::pilot_position_at().read::<i32>() {
        Some(position) if position != 0 => position,
        _ => {
            fail_with(c"slot_pilot_position");
            return Take::Failed;
        }
    };
    c_api::slot_player(k).offset(player::CONTROL_POSITION).store_plain(position);
    let held = hold_flight_flag();
    let mut controller = Address::NULL;
    let faulted = guard::catch(Filter::AccessViolation, || {
        c_api::call_with_ship(take_entry, ship);
        controller = c_api::canonical_controller();
    })
    .is_err();
    if let Some((flag, was)) = held {
        flag.store_plain(was);
    }
    if faulted {
        fail_with(c"slot_take_fault");
        return Take::Failed;
    }
    let vtable = c_api::controller_vtable();
    if controller.is_null()
        || controller.read::<Address>() != Some(vtable)
        || controller.offset(player_controller::proposed::CONTROLLED.offset).read::<Address>() != Some(ship)
        || c_api::ship_holds(ship, controller) != 1
    {
        fail_with(c"slot_take_controller");
        return Take::Failed;
    }
    let copy = c_api::slot_vtable_copy(k);
    if controller.compare_exchange_u64(vtable.value() as u64, copy.value() as u64) != vtable.value() as u64 {
        fail_with(c"slot_controller_vtable");
        return Take::Failed;
    }
    c_api::set_slot_controller(k, controller);
    c_api::slot_set_routes(k);
    Take::Taken
}
