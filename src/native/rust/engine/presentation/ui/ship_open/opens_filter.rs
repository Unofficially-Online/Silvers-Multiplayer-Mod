//! The answer X4's sound occlusion asks: yes for the ship a seated player 2..N sits in, else X4's own answer.
use x4::Ordering;
use x4::c::Opaque;
use x4::data::ship;

use super::c_api::{self, PLAYER_SLOTS};
use super::state::{OpenFn, STATE};

/// The slot (2..N) whose player sits in this ship now; 0 none (sopen_slot_of).
pub fn filter_slot(ship: Opaque) -> u32 {
    if ship.is_null() {
        return 0;
    }
    (2..=PLAYER_SLOTS).find(|&k| c_api::seated_in(k, ship) != 0).unwrap_or(0)
}

/// X4's "is the ship open": yes for a seated slot's ship, as for a ship whose pilot sits at its post
/// (sopen_wrapper).
pub fn filter_open(ship: Opaque) -> u8 {
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    if filter_slot(ship) != 0 {
        STATE.slot_answers.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    let original = match STATE.original_override.get() {
        Some(original) => original,
        None => ship::proposed::function::IS_OPEN_TO_PILOT.as_c_fn::<OpenFn>(),
    };
    original(ship)
}
