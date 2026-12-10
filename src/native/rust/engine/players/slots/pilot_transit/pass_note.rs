//! Noting a pass (ptran_gate_test, any thread): X4's answer to its player test unchanged; the passing ship's ID
//! noted when it is this client's slot's seated ship.
use x4::{Address, Ordering, data};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// Slot `slot`'s seated ship (NULL: not seated, no player).
fn own_ship(slot: u32) -> Address {
    if c_api::slot_seated(slot) && !c_api::slot_player(slot).is_null() {
        c_api::slot_ship(slot)
    } else {
        Address::NULL
    }
}

/// After X4's answer: note `ship` when it is this client's slot's ship with a runtime ID.
pub fn note(ship: Address) {
    if !c_api::installed() || ship.is_null() {
        return;
    }
    let slot = c_api::present_slot();
    if !(2..=PLAYER_SLOTS as u32).contains(&slot) {
        return;
    }
    let own = own_ship(slot);
    if own.is_null() || ship != own {
        return;
    }
    let Some(id) = ship.offset(data::component::RUNTIME_ID.offset).read::<u64>() else { return };
    if id != 0 {
        STATE.pending.store(id as i64, Ordering::SeqCst);
        STATE.notes.fetch_add(1, Ordering::SeqCst);
    }
}
