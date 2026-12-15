//! The player's control, object, room and teleport changes in X4's posting order.
use x4::Address;
use x4::data::{
    changed_object_event, changed_room_event, component, control_started_event, control_stopped_event,
    teleport_successful_event,
};
use x4::guard::{Filter, catch};

use super::c_api;
use super::md_events::Event;
use super::types::PLAYER_SLOTS;

/// Defer changes between distinct, known IDs only.
pub fn post(player: Address, table: u32, old: u64, new: u64, now: f64) {
    if old != 0 && new != 0 && old != new {
        Event::change(table, old, new).deferred(player, now);
    }
}

/// A missing or unreadable object has ID zero.
fn runtime(object: Address) -> u64 {
    if object.is_null() { 0 } else { object.offset(component::RUNTIME_ID.offset).read().unwrap_or(0) }
}

/// Keep the component ID if its virtual class call faults. Tests need only the ID.
pub fn control_of(object: Address, id: &mut u64, class: &mut u32) {
    *id = 0;
    *class = component::proposed::CLASS_NONE;
    let value = runtime(object);
    if value == 0 {
        return;
    }
    *id = value;
    if c_api::event_test() != 0 {
        return;
    }
    let result = catch(Filter::AccessViolation, || {
        let table = object.read::<Address>().filter(|p| !p.is_null())?;
        let slot = table.offset(component::slot::CLASS_ID_VSLOT.offset());
        let get: extern "C" fn(Address) -> u32 = slot.load_plain::<Address>().as_c_fn()?;
        Some(get(object))
    });
    if let Ok(Some(value)) = result {
        *class = value;
    }
}

/// A control change can refer to a ship the player has already left.
pub fn control_id(k: u32, started: i32, id: u64, class: u32) {
    let mut now = 0.0;
    if (c_api::events_more() == 0 && c_api::event_test() == 0)
        || !(2..=PLAYER_SLOTS).contains(&k)
        || c_api::slot_player(k).is_null()
        || id == 0
        || c_api::suit_time(&mut now) == 0
    {
        return;
    }
    let table = if started != 0 {
        control_started_event::global::VTABLE
    } else {
        control_stopped_event::global::VTABLE
    };
    Event::change(table.rva, id, u64::from(class)).immediate(k, 0, now);
}

/// Read the ship of a seated additional player before deciding whether to post.
pub fn control(k: u32, started: i32) {
    if !(2..=PLAYER_SLOTS).contains(&k) || c_api::seated(k) == 0 {
        return;
    }
    let mut id = 0u64;
    let mut class = component::proposed::CLASS_NONE;
    control_of(c_api::seat_ship(k), &mut id, &mut class);
    control_id(k, started, id, class);
}

/// Read the ship before the room, checking the seat separately for each.
pub fn location(k: u32, ship: &mut u64, room: &mut u64) {
    *room = 0;
    *ship = 0;
    if c_api::seated(k) != 0 && !c_api::seat_ship(k).is_null() {
        *ship = runtime(c_api::seat_ship(k));
    }
    if c_api::seated(k) != 0 && !c_api::seat_room(k).is_null() {
        *room = runtime(c_api::seat_room(k));
    }
}

/// Post the two deferred changes before the immediate teleport to the new room.
pub fn changed(k: u32, old_object: u64, old_room: u64) {
    let mut now = 0.0;
    if (c_api::events_on() == 0 && c_api::event_test() == 0)
        || c_api::slot_player(k).is_null()
        || c_api::suit_time(&mut now) == 0
    {
        return;
    }
    let mut object = 0u64;
    let mut room = 0u64;
    location(k, &mut object, &mut room);
    post(c_api::slot_player(k), changed_object_event::global::VTABLE.rva, old_object, object, now);
    post(c_api::slot_player(k), changed_room_event::global::VTABLE.rva, old_room, room, now);
    if (c_api::events_more() != 0 || c_api::event_test() != 0)
        && old_room != 0
        && room != 0
        && old_room != room
    {
        Event {
            table: teleport_successful_event::global::VTABLE.rva,
            size: teleport_successful_event::proposed::SIZE,
            first: old_room,
            second: room,
        }
        .immediate(k, 0, now);
    }
}
