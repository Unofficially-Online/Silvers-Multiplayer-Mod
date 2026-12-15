//! U::Player's slot 76 (on_teleport) as ours: who a TeleportEvent is for and what is done with it.
use x4::{Address, CText, Ordering, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::move_apply::{self, Teleport};
use super::rows_write::{self, Event};
use super::state::STATE;
use super::{board_apply, fail};

/// The slot 2..N whose player `entity` is, 0 none (the handler's search, NULL never matches).
fn slot_of(entity: Address) -> u32 {
    if entity.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS as u32).find(|&slot| c_api::slot_player(slot) == entity).unwrap_or(0)
}

/// The row's view of the event for slot `slot`, with the room the player was in.
fn row_event(slot: u32, old: Address, event: &Teleport) -> Event {
    Event {
        slot,
        room: event.room,
        old,
        place: event.place,
        control: event.control,
        posted: event.posted,
        bare: event.bare,
    }
}

/// U::Player's slot 76, every TeleportEvent X4 dispatches: X4's handler for anyone but a slot's player; that one is
/// moved, noted for the board, refused with X4's failure event in its scope, or held (ptele_handler).
pub fn handle(entity: Address, event: &Teleport) {
    let slot = slot_of(entity);
    if slot == 0 || entity != event.target {
        if !entity.is_null() && entity == c_api::p1() && entity == event.target {
            let from =
                entity.offset(data::component::PARENT.offset).read::<Address>().unwrap_or(Address::NULL);
            rows_write::write_row(&row_event(1, from, event), &["x4"]);
        }
        STATE.counts.passed.fetch_add(1, Ordering::SeqCst);
        move_apply::call_x4(entity, event);
        return;
    }
    let old = c_api::slot_player(slot)
        .offset(data::component::PARENT.offset)
        .read::<Address>()
        .unwrap_or(Address::NULL);
    if !move_apply::room_takes(event.room) {
        // X4's failure event only, in the slot's scope where one can open.
        let entered = if c_api::scope_slot() != 0 { false } else { c_api::slot_enter(slot) != 0 };
        STATE.counts.refused.fetch_add(1, Ordering::SeqCst);
        rows_write::write_row(&row_event(slot, old, event), &["refused"]);
        move_apply::call_x4(entity, event);
        if entered && c_api::slot_leave(slot) == 0 {
            fail(c_api::leave_named(CText::of(c"teleport_leave")));
        }
        return;
    }
    let suited = c_api::death_armed() != 0 && c_api::death_out(slot) == 2 && board_apply::board_on();
    let held = if suited { board_apply::note(slot, event) } else { move_apply::apply(slot, event) };
    let Some(why) = held else {
        let what = if suited {
            "board"
        } else if STATE.room_entry.get() != 0 {
            "applied entry"
        } else {
            "applied"
        };
        rows_write::write_row(&row_event(slot, old, event), &[what]);
        return;
    };
    STATE.counts.held.fetch_add(1, Ordering::SeqCst);
    STATE.slots[slot as usize].held.fetch_add(1, Ordering::SeqCst);
    rows_write::write_row(&row_event(slot, old, event), &["held:", why]);
}
