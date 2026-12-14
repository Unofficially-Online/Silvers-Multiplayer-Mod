//! Inside slot k's scope ship k's pilot post holds P_k, so X4's ship answers slot k's player as its pilot;
//! outside every scope the post table is as X4 left it. X4 asks a ship for its pilot from the ship's side:
//! its post table (16-byte entries by post index, the entity at +8). The entry is written at the scope's
//! entry when slot k sits at its controls (or in its seat of a docked ship) and the entry is empty; it goes
//! back at the leave while it is still that ship's and holds P_k. Held (native_gate_pilot_slots_post =
//! 'held', an experiment, off): the entry stays P_k after the scope for as long as slot k sits at its
//! controls, as X4's own player sits in it; it goes back once the slot leaves them. The state is C's
//! (c_shared.h: the tests read it by name).
use x4::Address;
use x4::data::{component, control_post_entry, ship, std_vector};

use super::c_api::{self, Counter, PslotSlot};

/// The setting's 'held' value (pslot_post_on == 2).
const HELD: i32 = 2;

/// Slot `s`'s pilot post entry's entity word on its seated ship (C's pslot_post_cell_of): None when the ship
/// is gone or another (its runtime ID read back differs), or its post table is unreadable or too short.
pub fn cell_of(s: *const PslotSlot) -> Option<Address> {
    let ship = c_api::record_ship(s);
    let runtime = ship.offset(component::RUNTIME_ID.offset).read::<u64>();
    if ship.is_null() || runtime != Some(c_api::record_runtime(s)) {
        return None;
    }
    let posts = ship.offset(ship::CONTROL_POSTS);
    let table = posts.offset(std_vector::proposed::BEGIN).read::<Address>()?;
    let end = posts.offset(std_vector::proposed::END).read::<Address>()?;
    let entry = control_post_entry::proposed::SIZE as usize;
    let needed = entry * (c_api::record_post(s) as usize + 1);
    if table.is_null() || end < table || end.value() - table.value() < needed {
        return None;
    }
    Some(table.offset(entry * c_api::record_post(s) as usize + control_post_entry::proposed::ENTITY.offset))
}

/// The entity the entry holds now; None when unreadable (C's read_local of the cell).
fn holder(cell: Address) -> Option<Address> {
    cell.read::<Address>()
}

/// The entry is still ship k's and holds P_k.
fn still_ours(s: *const PslotSlot, cell: Address) -> bool {
    cell_of(s) == Some(cell) && holder(cell) == Some(c_api::record_player(s))
}

/// What the entry held before goes back (the drop's and the leave's end); lost when it is no longer ours.
fn give_back(k: u32, s: *const PslotSlot, cell: Address) -> bool {
    if !still_ours(s, cell) {
        c_api::post_count(Counter::Lost);
        return false;
    }
    cell.store_plain(c_api::post_saved(k));
    true
}

/// At its controls: seated, not on foot, with its controller (the held setting keeps the entry then).
fn at_controls(s: *const PslotSlot) -> bool {
    c_api::record_seated(s) != 0 && c_api::record_walking(s) == 0 && !c_api::record_controller(s).is_null()
}

/// A held entry goes back with the seat (C's pslot_post_drop: the release, the seat's end).
pub fn drop_held(k: u32, s: *const PslotSlot) {
    let cell = c_api::post_cell(k);
    if cell.is_null() {
        return;
    }
    c_api::post_cell_set(k, Address::NULL);
    if give_back(k, s, cell) {
        c_api::post_count(Counter::Dropped);
    }
}

/// The scope's entry (C's pslot_post_enter): the empty entry takes P_k.
pub fn enter(k: u32, s: *const PslotSlot) {
    let held = c_api::post_cell(k);
    if !held.is_null() {
        // held since an earlier scope
        if c_api::post_on() == HELD && at_controls(s) && still_ours(s, held) {
            return;
        }
        drop_held(k, s);
    }
    c_api::post_cell_set(k, Address::NULL);
    // at its controls, or in its seat of a docked ship, where X4's own player stays at the pilot post too
    let seat = c_api::record_seated(s) != 0 && c_api::record_walking(s) == 0;
    let at_post = !c_api::record_controller(s).is_null() || c_api::record_docked(s) != 0;
    if c_api::post_on() == 0 || !seat || !at_post {
        return;
    }
    let Some((cell, now)) = cell_of(s).and_then(|cell| Some((cell, holder(cell)?))) else {
        c_api::post_count(Counter::Unreadable);
        return;
    };
    if now == c_api::record_player(s) {
        c_api::post_count(Counter::Same);
        return;
    }
    if !now.is_null() {
        // somebody X4 put there: theirs
        c_api::post_count(Counter::Taken);
        return;
    }
    c_api::post_saved_set(k, now);
    cell.store_plain(c_api::record_player(s));
    c_api::post_cell_set(k, cell);
    c_api::post_count(Counter::Swaps);
}

/// The scope's leave (C's pslot_post_leave): the entry goes back unless the held setting keeps it.
pub fn leave(k: u32, s: *const PslotSlot) {
    let cell = c_api::post_cell(k);
    if cell.is_null() {
        return;
    }
    if c_api::post_on() == HELD && at_controls(s) {
        c_api::post_count(Counter::Held);
        return;
    }
    c_api::post_cell_set(k, Address::NULL);
    give_back(k, s, cell);
}
