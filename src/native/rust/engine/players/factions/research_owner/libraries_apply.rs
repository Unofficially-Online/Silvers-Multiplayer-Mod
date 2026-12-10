//! The libraries' exchange: player 1 and slot k's player change library vectors for a scope (nothing is copied
//! into them), and change back when it closes. SIMULATION-AFFECTING: the players' libraries are X4 state.
use x4::data::player;
use x4::{Address, Ordering};

use super::c_api;
use super::kinds_resolve::kind_of;
use super::state::STATE;
use super::types::{KIND_OWN, KIND_SHARED, LIBRARY_BYTES};

/// The two players' library vectors change places (rsch_exchange: C's three memcpy, plain).
fn exchange(a: Address, b: Address) {
    let (a_library, b_library) = (a.offset(player::BLUEPRINTS), b.offset(player::BLUEPRINTS));
    let held = a_library.load_plain::<[u8; LIBRARY_BYTES]>();
    a_library.store_plain(b_library.load_plain::<[u8; LIBRARY_BYTES]>());
    b_library.store_plain(held);
    STATE.exchanges.fetch_add(1, Ordering::SeqCst);
}

/// Player 1 and slot k's player exchange libraries until `close(k)`; true when this call did it (rsch_open_for).
pub fn open_for(k: u32) -> bool {
    let p1 = c_api::player(1);
    let pk = c_api::player(k);
    if !STATE.armed.is_set() || k < 2 || p1.is_null() || pk.is_null() || p1 == pk {
        return false;
    }
    if STATE.open.get() != 0 {
        STATE.nested.fetch_add(1, Ordering::SeqCst);
        return false;
    }
    exchange(p1, pk);
    STATE.open.set(k);
    true
}

/// The exchange of `open_for(k)` back (rsch_close).
pub fn close(k: u32) {
    let p1 = c_api::player(1);
    let pk = c_api::player(k);
    if STATE.open.get() == 0 || STATE.open.get() != k {
        return;
    }
    if !p1.is_null() && !pk.is_null() {
        exchange(p1, pk);
    }
    STATE.open.set(0);
}

/// Slot k's own scope opens: in coop it shows the one shared library (rsch_slot_enter).
pub fn slot_enter(k: u32) {
    if STATE.armed.is_set() && kind_of(k) == KIND_SHARED {
        let _ = open_for(k);
    }
}

/// Slot k's own scope closes (rsch_slot_leave).
pub fn slot_leave(k: u32) {
    if STATE.armed.is_set() {
        close(k);
    }
}

/// A scope in which X4's own player stands for slot k: in factions mode it shows slot k's library
/// (rsch_view_enter).
pub fn view_enter(k: u32) {
    if STATE.armed.is_set() && kind_of(k) == KIND_OWN {
        let _ = open_for(k);
    }
}

/// That scope closes (rsch_view_leave).
pub fn view_leave(k: u32) {
    if STATE.armed.is_set() {
        close(k);
    }
}
