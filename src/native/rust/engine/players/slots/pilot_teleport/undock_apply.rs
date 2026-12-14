//! The undock key on foot: X4's TeleportTo for slot k's player to its own ship docked under the container it
//! stands in.
use x4::guard::{self, Filter};
use x4::{Address, CText, Ordering, data, image};

use super::c_api;
use super::fail;
use super::state::STATE;
use super::types::TREE_DEPTH;

/// The first container from a component up, the component itself included: X4's IsClass on each, a fault or an
/// unreadable link ends with NULL (ptele_container).
fn find_container(start: Address) -> Address {
    let mut component = start;
    for _ in 0..TREE_DEPTH {
        let Some(object) = component.component() else { break };
        let answer = guard::catch(Filter::AccessViolation, || {
            object.is_class_live(data::class_id::proposed::CONTAINER as i32)
        });
        match answer {
            Ok(Some(true)) => return component,
            Ok(Some(false)) => {}
            Ok(None) | Err(_) => return Address::NULL,
        }
        match component.offset(data::component::PARENT.offset).read::<Address>() {
            Some(parent) => component = parent,
            None => return Address::NULL,
        }
    }
    Address::NULL
}

/// `component` is `above` or hangs under it within the walk's depth (ptele_below).
fn is_below(start: Address, above: Address) -> bool {
    let mut component = start;
    for _ in 0..TREE_DEPTH {
        if component.is_null() {
            break;
        }
        if component == above {
            return true;
        }
        match component.offset(data::component::PARENT.offset).read::<Address>() {
            Some(parent) => component = parent,
            None => return false,
        }
    }
    false
}

/// Nothing to do for the key: unarmed, X4's functions missing, the slot not walking, or no game time (C's first
/// condition, in its order); X4's game time into `now`.
fn key_idle(slot: u32, now: &mut f64) -> bool {
    STATE.armed.get() == 0
        || STATE.installed.get() == 0
        || c_api::failed() != 0
        || !c_api::teleport_to_set()
        || !c_api::may_set()
        || c_api::slot_seated(slot) == 0
        || c_api::slot_walking(slot) == 0
        || c_api::slot_player(slot).is_null()
        || c_api::slot_dead(slot) != 0
        || c_api::time_set() == 0
        || c_api::time_now(now) == 0
}

/// A conversation runs: X4's conversation manager is there and its state is not idle.
fn conversation_busy() -> bool {
    let manager = image::address_in(c_api::image_base(), data::conversation_manager::global::INSTANCE.rva);
    match manager.read::<Address>() {
        Some(conversation) if !conversation.is_null() => {
            matches!(conversation.offset(data::conversation_manager::STATE).read::<i32>(),
                     Some(state) if state != data::conversation_manager::proposed::STATE_IDLE as i32)
        }
        _ => false,
    }
}

/// X4's may-teleport and, on its yes, the UI's notice (client k's own UI only) and TeleportTo, inside C's one
/// guard; X4's answer (ptele_undock_key's __try block).
fn teleport_home(slot: u32, ship: Address, now: f64) -> i32 {
    let player = c_api::slot_player(slot);
    let may = c_api::call_may(player, ship);
    if may == 1 {
        let capture = c_api::capture_slot();
        if (if capture != 0 { capture } else { 1 }) == slot && c_api::notice_set() {
            let base = c_api::image_base();
            let owner =
                image::address_in(base, data::input::global::FEEDBACK_MANAGER.rva).load_plain::<Address>();
            let empty = image::address_in(base, data::string::global::EMPTY_STRING.rva);
            c_api::call_notice(
                owner,
                data::input::proposed::ACTION_UNDOCK,
                data::ui::proposed::INPUT_FEEDBACK_STATE_UNDOCK,
                data::ui::proposed::ACTION_NOTICE_KIND,
                empty,
            );
        }
        c_api::call_teleport_to(c_api::slot_player(slot), ship, now);
    }
    may
}

/// Slot `slot`'s UNDOCK on foot, from its replayed record (pilot_death's home key, in the slot's scope or none):
/// always true (the key is this module's) (ptele_undock_key).
pub fn undock_key(slot: u32) -> bool {
    let mut now = 0f64;
    STATE.counts.keys.fetch_add(1, Ordering::SeqCst);
    if key_idle(slot, &mut now) {
        STATE.counts.keys_none.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    if conversation_busy() {
        STATE.counts.keys_busy.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    let container = find_container(c_api::slot_at(slot));
    let ship = c_api::slot_ship(slot);
    if container.is_null() || ship.is_null() || !is_below(ship, container) {
        STATE.counts.keys_none.fetch_add(1, Ordering::SeqCst);
        return true; // X4: nothing
    }
    let own = c_api::scope_slot() == slot;
    if !own && (c_api::scope_slot() != 0 || c_api::slot_enter(slot) == 0) {
        STATE.counts.keys_refused.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    let answer = guard::catch(Filter::AccessViolation, || teleport_home(slot, ship, now));
    if !own && c_api::slot_leave(slot) == 0 {
        fail(c_api::leave_named(CText::of(c"undock_leave")));
    }
    let Ok(may) = answer else {
        fail(CText::of(c"undock_fault"));
        return true;
    };
    let counter = if may == 1 { &STATE.counts.keys_moved } else { &STATE.counts.keys_refused };
    counter.fetch_add(1, Ordering::SeqCst);
    true
}
