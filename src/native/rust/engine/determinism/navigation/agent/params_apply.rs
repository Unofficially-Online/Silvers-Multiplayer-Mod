//! A fixture's first flight-parameter refresh at a fixed point (tick 1, by the registry and the snapshot
//! fixture), once per actor; a hot joiner's actors marked done with their parameters as loaded (params_once,
//! params_keep). UI thread.
use x4::c::Opaque;

use super::c_api;
use super::state::STATE;
use super::types::ParamsFn;

/// Refresh actor `actor`'s (1-based) parameters by `original` once; true when it is a ship actor with a
/// controller and a destination (refreshed now or before).
pub fn once(original: ParamsFn, actor: u32, controller: Opaque, destination: Opaque) -> bool {
    if c_api::ship_actor(actor) == 0 || controller.value() == 0 || destination.value() == 0 {
        return false;
    }
    let index = actor as usize - 1;
    if STATE.params.done.at(index) != 0 {
        return true;
    }
    original(controller, destination, 0);
    STATE.params.done.set_at(index, 1);
    STATE.params.calls.bump();
    true
}

/// A hot joiner's fixture actor (session/snapshot_fixture.h): marked done without the refresh the session
/// made at its tick 1 (the joiner's parameters stay as loaded); true for a ship actor.
pub fn keep(actor: u32) -> bool {
    if c_api::ship_actor(actor) == 0 {
        return false;
    }
    let index = actor as usize - 1;
    if STATE.params.done.at(index) == 0 {
        STATE.params.done.set_at(index, 1);
        STATE.params.kept.bump();
    }
    true
}
