//! Is it still this fixture: a fixture's Agent still belongs to the ship in its actor slot (the same
//! component, the same runtime ID), else the fixture is retired with a fault row (C's flight_identity,
//! flight_retire, flight_sample_for).
use x4::Address;
use x4::data::{component, flight_control_model, navigation_agent};

use super::c_api;
use super::faults_log::fault;
use super::state::STATE;
use super::types::{ACTOR_SLOTS, FAULT_STALE_MODEL, Sample};

/// Slot `i` (0-based) still holds the ship whose Agent is `agent`: (it does, the runtime ID found or 0).
/// Guarded reads, as C's x4_navigation_agent_read_component_at and read_local.
pub fn identity(i: u32, agent: Address) -> (bool, u64) {
    let Some(object) = agent.offset(navigation_agent::COMPONENT).read::<Address>() else {
        return (false, 0);
    };
    if object.is_null() {
        return (false, 0);
    }
    let Some(id) = object.offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return (false, 0);
    };
    (object == c_api::actor_component(i) && id == c_api::actor_id(i), id)
}

/// Fixture slot `i` (0-based) is no longer one: its model and Agent forgotten, a fault row at `site`.
pub fn retire(i: u32, site: u32, other: u64) {
    let sample = &STATE.samples[i as usize];
    sample.agent.set(Address::NULL);
    sample.model.set(Address::NULL);
    fault(site, i + 1, other, false);
}

/// The fixture this model is, if it still is one: (its sample, its actor, 1-based).
pub fn sample_for(model: Address) -> Option<(&'static Sample, u32)> {
    let owner = model.offset(flight_control_model::proposed::AGENT).load_plain::<Address>();
    for i in 0..ACTOR_SLOTS as u32 {
        let sample = &STATE.samples[i as usize];
        if sample.model.get() == model && sample.agent.get() == owner {
            let (same, other) = identity(i, owner);
            if !same {
                retire(i, FAULT_STALE_MODEL, other);
                return None;
            }
            return Some((sample, i + 1));
        }
    }
    None
}
