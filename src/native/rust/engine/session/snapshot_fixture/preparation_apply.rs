//! First path release after admission. Verify every actor before any per-model registration.
use x4::{Address, os};

use super::c_api::{self as c, Finder};
use super::types::ACTORS;
use super::{actors_verify, flight_set, manifest_decode, x4_needs};

/// Check identities in manifest order, keeping a wreck's object without requiring its former agent.
fn identities(find: Finder, joining: bool) -> Option<[Address; ACTORS]> {
    c::stage(if joining { c"joiner_identity" } else { c"identity" });
    let mut slots = [Address::NULL; ACTORS];
    for (i, slot) in slots.iter_mut().enumerate() {
        c::attempt_actor.set(i as u32 + 1);
        if joining && c::dead(i) != 0 {
            if !actors_verify::object(i, find) {
                return None;
            }
        } else {
            *slot = actors_verify::native(i, find)?;
        }
    }
    Some(slots)
}

/// Set up one model in radar, parameter and steering order, leaving the failed stage visible.
fn register(i: usize, slots: Address, joining: bool) -> bool {
    let actor = i as u32 + 1;
    c::attempt_actor.set(actor);
    c::stage(if joining { c"joiner_radar_registration" } else { c"radar_registration" });
    if c::initial_radar() != 0 {
        let ok = if joining { c::join_radar(actor) } else { c::register_radar(actor) };
        if ok == 0 {
            return false;
        }
    }
    c::stage(if joining { c"joiner_parameters" } else { c"parameters" });
    if c::params_enabled() != 0 {
        if joining {
            if c::agent_matches(i as u32, x4_needs::agent(slots)) == 0 || c::keep(actor) == 0 {
                return false;
            }
        } else if !x4_needs::initialize(i, slots) {
            return false;
        }
    }
    c::stage(if joining { c"joiner_steering" } else { c"steering" });
    c::flight_installed() == 0 || flight_set::register(actor, slots, i32::from(!joining))
}

/// A joiner receives no new mission enrolment events, so it enrolls all twelve after registration.
pub fn run(find: Finder, joining: bool) -> bool {
    let Some(slots) = identities(find, joining) else {
        return false;
    };
    c::stage(if joining { c"joiner_radar_wait" } else { c"radar_wait" });
    c::attempt_actor.set(0);
    if !x4_needs::radar_ready() {
        return false;
    }
    for (i, slot) in slots.into_iter().enumerate() {
        if joining && slot.is_null() {
            continue;
        }
        if !register(i, slot, joining) {
            return false;
        }
    }
    if joining {
        for i in 0..ACTORS {
            manifest_decode::mark(i);
        }
    }
    c::clear_check();
    c::prepared.set(ACTORS as u32);
    c::prepared_tick.set(c::issued());
    c::stage(if joining { c"joiner_complete" } else { c"complete" });
    c::attempt_actor.set(0);
    true
}

/// Only a new session samples the prepared banks and thread's game time before registration.
pub fn prepare() -> bool {
    if c::configured.get() == 0 || c::prepared.get() != 0 {
        return true;
    }
    let base = c::base_tick();
    c::stage(c"guard");
    c::attempt_tick.set(c::issued());
    c::attempt_ui.set(u32::from(os::thread_id() == c::ui_thread()));
    c::attempt_main.set(u32::from(os::thread_id() == c::main_thread()));
    if c::bound.get() != ACTORS as u32
        || c::failures.get() != 0
        || c::issued() != base.wrapping_add(1)
        || os::thread_id() != c::ui_thread()
    {
        return false;
    }
    if base == 0 && (c::prepared_banks() == 0 || !x4_needs::valid_time()) {
        return false;
    }
    run(x4_needs::registry(), base != 0)
}
