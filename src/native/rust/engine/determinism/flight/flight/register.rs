//! A fixture's model registered: the Agent from the ship's pathing slots, its flight model when it is a
//! Steering model owned by that Agent; with the initial angles the model drawn, or for a hot joiner kept as
//! its load gave it (C's flight_register_with, flight_register).
use x4::Address;
use x4::data::{flight_control_model, navigation_agent};

use super::c_api;
use super::model_init::{init_model, steering_vtable, x4_random};
use super::state::{STATE, sample};

/// Register fixture ship `actor` (1-based) whose pathing slots are at `slots`; `init` false: a hot joiner's
/// model is marked drawn without a draw. False: not installed, not a ship, not this Agent's Steering model.
pub fn register_with(actor: u32, slots: Address, init: bool) -> bool {
    if !STATE.installed.is_set() || !c_api::actor_is_ship(actor) || slots.is_null() {
        return false;
    }
    let agent = Address::new(slots.value().wrapping_sub(navigation_agent::STATE_BANKS));
    let Some(model) = agent.offset(navigation_agent::FLIGHT_MODEL).read::<Address>() else {
        return false;
    };
    let Some(vtable) = model.read::<Address>() else {
        return false;
    };
    if model.offset(flight_control_model::proposed::AGENT).read::<Address>() != Some(agent) {
        return false;
    }
    let s = sample(actor);
    s.agent.set(agent);
    if vtable != steering_vtable() {
        s.model.set(Address::NULL);
        return false;
    }
    s.model.set(model);
    if STATE.initial.is_set() && !init {
        if s.initialized_model.get() != model {
            s.initialized_model.set(model);
            STATE.registration_kept.bump();
        }
    } else if STATE.initial.is_set() {
        let before = s.init_generation.get();
        init_model(x4_random(), s, actor, model);
        if s.init_generation.get() != before {
            STATE.registration_inits.bump();
        }
    }
    true
}
