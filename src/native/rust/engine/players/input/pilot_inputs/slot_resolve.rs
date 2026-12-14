//! Resolve one saved ship, including a replacement hull and temporary stock controllers.
use core::ffi::CStr;

use x4::Address;

use super::c_api::{self as c, Registry, Slot};
use super::x4_needs as game;

/// Match both back pointers before accepting the agent and its possibly null solver.
fn flight(object: Address, controller: &mut Address) -> Result<(Address, Address), &'static CStr> {
    if !game::read_controller(object, controller) {
        return Err(c"controller_unreadable");
    }
    if controller.is_null() {
        return Err(c"no_controller");
    }
    if game::controller_object(*controller) != Some(object) {
        return Err(c"controller_back");
    }
    let agent = game::agent(*controller).ok_or(c"no_agent")?;
    if game::agent_object(agent) != Some(object) {
        return Err(c"agent_back");
    }
    let solver = game::solver(agent).ok_or(c"solver")?;
    Ok((agent, solver))
}

/// Remember a hull without an NPC pilot only on its first stock resolution.
fn bare(slot: Slot, missing: Option<&'static CStr>) -> bool {
    if slot.is_bare() {
        return true;
    }
    if let Some(reason) = missing
        && !slot.seen()
        && slot.stock_number().is_some()
    {
        slot.mark_bare(reason);
        return true;
    }
    false
}

/// Count every highway resolution while retaining the first tick and slot only.
fn highway(number: u32) {
    c::count_highway();
    if c::highway_first.get() == 0 {
        c::highway_first.set(if c::issued() != 0 { c::issued() } else { 1 });
        c::highway_slot.set(number);
    }
}

/// A seen stock ship may lose its normal flight chain while docking or riding a highway.
fn temporary(slot: Slot, object: Address, player: Address, controller: Address) -> bool {
    if controller.is_null() {
        return false;
    }
    let Some(number) = slot.stock_number() else {
        return false;
    };
    let Some(reason) = game::temporary_controller(controller) else {
        return false;
    };
    slot.accept(object, player, None);
    slot.reason(reason);
    if reason == c"highway" {
        highway(number);
    }
    true
}

/// Reverse the stable ID once, then require a matching runtime ID on every registry lookup.
pub fn resolve(slot: Slot, registry: Registry, player: Address) -> bool {
    slot.begin();
    if slot.dead() {
        return slot.refuse(c"dead");
    }
    if !slot.reversed() {
        slot.bind(c::reverse(slot.saved()));
    }
    if slot.runtime() == 0 {
        return slot.refuse(c"no_runtime");
    }
    let Some(object) = registry.lookup(slot) else {
        return slot.refuse(c"no_registry");
    };
    slot.found(object);
    if object.is_null() {
        return slot.refuse(c"not_found");
    }
    let renewed = slot.renewed();
    let Some(id) = game::runtime(object).filter(|&id| id == slot.runtime()) else {
        return slot.refuse(if renewed { c"renewed_id" } else { c"id" });
    };
    if renewed {
        return slot.accept(object, player, None);
    }
    if c::identity(id) != slot.saved() {
        return slot.refuse(c"identity");
    }
    let mut controller = Address::NULL;
    let chain = flight(object, &mut controller);
    if bare(slot, chain.err()) {
        return slot.accept(object, player, None);
    }
    match chain {
        Ok(pair) => slot.accept(object, player, Some(pair)),
        Err(reason) => temporary(slot, object, player, controller) || slot.refuse(reason),
    }
}
