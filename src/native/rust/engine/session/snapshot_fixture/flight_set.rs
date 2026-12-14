//! Register a restored model without installing a replacement for a spline or an absent model.
use x4::{Address, CText};

use super::c_api as c;
use super::types::ACTORS;
use super::x4_needs as game;

/// Only a session's steering model receives the initial draw.
pub fn register(actor: u32, slots: Address, init: i32) -> bool {
    if !(1..=ACTORS as u32).contains(&actor) || slots.is_null() {
        return false;
    }
    let i = actor as usize - 1;
    let agent = game::agent(slots);
    let Some(model) = game::model(agent) else {
        return false;
    };
    c::attempt_model.set(0);
    if model.is_null() {
        c::clear_model(i);
        c::set_kind(i, CText::of(c"none"));
        return true;
    }
    let Some(table) = model.read::<Address>() else {
        return false;
    };
    if game::model_owner(model) != Some(agent) {
        return false;
    }
    if let Some(rva) = game::model_rva(table) {
        c::attempt_model.set(rva);
    }
    if table == game::spline_table() {
        if !c::spline(model, agent) {
            return false;
        }
        c::clear_model(i);
        c::set_kind(i, CText::of(c"spline"));
        return true;
    }
    if table != game::steering_table() {
        return false;
    }
    c::set_kind(i, CText::of(c"steering"));
    c::register_flight(actor, slots, init) != 0
}
