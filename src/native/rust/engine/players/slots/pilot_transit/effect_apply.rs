//! The effect in the scope (ptran_scope_pass, every UI frame in this client's own presentation scope): X4's player
//! branch of the gate pass for the noted ship, as the pass runs it for X4's own player.
use x4::guard::{self, Filter};
use x4::{Address, AtomicI64, Ordering, data};

use super::c_api;
use super::state::STATE;

/// Count one.
fn bump(counter: &AtomicI64) {
    counter.fetch_add(1, Ordering::SeqCst);
}

/// X4's player through the universe X4's functions name (NULL when a read fails or either is NULL).
fn x4_player() -> Address {
    let Some(universe) = c_api::universe_at().read::<Address>() else { return Address::NULL };
    if universe.is_null() {
        return Address::NULL;
    }
    universe.offset(data::universe::PLAYER.offset).read::<Address>().unwrap_or(Address::NULL)
}

/// C's __try block: X4's player ship must be the noted one, the camera in the cockpit, then the cockpit's
/// effect; true when it was started.
fn effect_steps(noted: u64, player: Address) -> bool {
    let ship = c_api::player_ship_out();
    let id =
        if ship.is_null() { None } else { ship.offset(data::component::RUNTIME_ID.offset).read::<u64>() };
    if id != Some(noted) {
        bump(&STATE.other);
        return false;
    }
    if c_api::external_view() {
        bump(&STATE.external);
        return false;
    }
    let controlled = c_api::controlled_of(player);
    let cockpit = if controlled.is_null() { Address::NULL } else { c_api::cockpit_of(controlled) };
    if cockpit.is_null() {
        bump(&STATE.other);
        return false;
    }
    c_api::gate_effect(cockpit);
    true
}

/// The noted pass, once, in this client's presentation scope; a fault turns the module off on this client.
pub fn scope_pass() {
    if !c_api::installed() || !c_api::present_open() {
        return;
    }
    let noted = STATE.pending.swap(0, Ordering::SeqCst) as u64;
    if noted == 0 {
        return;
    }
    bump(&STATE.passes);
    let player = x4_player();
    if player.is_null() {
        bump(&STATE.other);
        return;
    }
    let outcome =
        c_api::with_rng_held(|| guard::catch(Filter::AccessViolation, || effect_steps(noted, player)));
    match outcome {
        Err(_) => {
            bump(&STATE.faults);
            c_api::set_why_gate_fault();
            c_api::uninstall();
        }
        Ok(true) => bump(&STATE.effects),
        Ok(false) => {}
    }
}
