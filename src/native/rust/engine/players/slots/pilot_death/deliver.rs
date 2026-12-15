//! Deliver deferred events in the seated player's scope and keep events with only shared listeners.
use x4::c::Opaque;
use x4::data::{event_source, listener_entry::proposed};
use x4::{Address, CText, image};

use super::c_api;
use super::state::STATE;
use super::types::PLAYER_SLOTS;

/// A negative slot means its scope was open already and belongs to the caller.
pub fn enter(source: Opaque) -> i32 {
    if source.is_null() || c_api::events_more() == 0 {
        return 0;
    }
    for k in 2..=PLAYER_SLOTS {
        if c_api::slot_player(k).value() != source.value() {
            continue;
        }
        if c_api::seated(k) == 0 {
            c_api::delivered_unseated_add();
            return 0;
        }
        if c_api::scope_slot() == k {
            c_api::delivered_inside_add();
            return -(k as i32);
        }
        if c_api::scope_enter(k) != 0 {
            c_api::delivered_scoped_add();
            return k as i32;
        }
        c_api::delivered_plain_add();
        return 0;
    }
    0
}

/// Close only a successful entry whose scope is still current.
pub fn leave(scope: i32) {
    if (2..=PLAYER_SLOTS as i32).contains(&scope) && c_api::scope_slot() == scope as u32 {
        c_api::scope_leave(scope as u32);
    }
}

/// Both signs forward to the same player's shared listeners.
pub fn forward(scope: i32, event: Opaque, time: f64) {
    let slot = scope.unsigned_abs();
    if (2..=PLAYER_SLOTS).contains(&slot) {
        c_api::event_forward(slot, Address::new(event.value()), time);
    }
}

/// Missing and unreadable entries are empty, as are matching endpoints.
pub fn empty(entry: Address) -> bool {
    if entry.is_null() {
        return true;
    }
    let Some(begin) = entry.offset(proposed::BEGIN).read::<Address>() else {
        return true;
    };
    entry.offset(proposed::END).read::<Address>().is_none_or(|end| begin == end)
}

/// The test lookup ignores the creation flag.
fn listeners(source: Address, kind: u32, create: u8) -> Address {
    if c_api::due_test() != 0 {
        return c_api::due_test_lookup(source, kind);
    }
    let at = image::address_in(c_api::native_base(), event_source::function::GET_LISTENERS_FOR_TYPE.rva);
    let get: extern "C" fn(Address, u32, u8) -> Address = at.as_c_fn().expect("listener lookup");
    get(source, kind, create)
}

/// The one-entry stand-in retains the original link that the delivery pass reads after the list.
fn batch(entry: Address) -> Address {
    let fake = STATE.due_fake.address();
    let mut behind = Address::NULL;
    if !entry.is_null() {
        behind = entry.offset(proposed::NEXT).read().unwrap_or(Address::NULL);
    }
    STATE.due_fake.bytes.set([0; 48]);
    fake.offset(proposed::BEGIN).store_plain(fake);
    fake.offset(proposed::END).store_plain(fake.offset(8));
    fake.offset(proposed::NEXT).store_plain(behind);
    c_api::due_batched_add();
    fake
}

/// Force batching only for a seated player with no listeners when the first player has some.
pub fn lookup(source: Address, kind: u32, create: u8) -> Address {
    let entry = listeners(source, kind, create);
    let first = c_api::first_player();
    if c_api::forward_on() == 0 || source.is_null() || first.is_null() || source == first {
        return entry;
    }
    for k in 2..=PLAYER_SLOTS {
        if c_api::slot_player(k) == source {
            if c_api::seated(k) != 0 && empty(entry) && !empty(listeners(first, kind, 0)) {
                return batch(entry);
            }
            break;
        }
    }
    entry
}

/// The order pass must pin the original routine before the listener lookup changes.
pub fn install() {
    if c_api::due_installed() != 0 {
        return;
    }
    if c_api::due_order() == 0 {
        c_api::due_reason(CText::of(c"event_order"));
    } else if c_api::page().is_null() || c_api::due_pin() == 0 {
        c_api::due_reason(CText::of(c"pins"));
    } else if c_api::due_patch() == 0 {
        c_api::due_reason(CText::of(c"site"));
    } else {
        c_api::due_set(1);
        c_api::due_reason(CText::of(c"-"));
    }
}

/// Retain ownership of the patch until the original call is back.
pub fn restore() {
    if c_api::due_installed() != 0 && c_api::due_unpatch() != 0 {
        c_api::due_set(0);
    }
}
