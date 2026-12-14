//! What the C unit sees of navigation upkeep while C code still reads it (tools/dev/rust_shell.py), and the
//! calls into the C neighbours.
use core::ffi::c_void;

use x4::Address;
use x4::c::{Opaque, Word, c_int, c_uint, flag};
use x4::data::navigation_controller;

use super::state::STATE;
use super::types::{ACTOR_CAPACITY, CadenceSample, SampleCells};
use super::{entry_install, entry_restore, lua_export, update_apply};

/// The address X4 calls through the entry: the C shell's `nav_move` (gate.c and nav_cadence compare the entry
/// with `(void *)nav_move`, so it is that one address in every use; declared in the card).
pub fn hook_code() -> Address {
    hook_code_c()
}

/// The component in actor slot `slot` (0-based), NULL when empty (registry's actor_components).
pub fn actor_component(slot: u32) -> Address {
    actor_component_c(slot)
}

/// The runtime ID actor slot `slot` (0-based) was filled with (registry's actor_ids).
pub fn actor_id(slot: u32) -> u64 {
    actor_id_c(slot)
}

/// The registry sees the owner of `controller` at field `offset` (the NAV kind).
pub fn registry_observe_owner(controller: Address, offset: usize) {
    registry_observe_owner_c(controller, offset as c_uint);
}

/// nav_cadence's counters before the call (inert unless armed).
pub fn cadence_enter(controller: Address, time: f64, cadence: &mut CadenceSample) {
    cadence_enter_c(controller, time, cadence);
}

/// nav_cadence's counters after the call; `other`: not a fixture ship's keyed call.
pub fn cadence_leave(controller: Address, cadence: &CadenceSample, other: u32, actor: u32) {
    cadence_leave_c(controller, cadence, other, actor);
}

/// actor_all keys the other ships' updates.
pub fn actor_all_on() -> bool {
    actor_all_on_c() != 0
}

/// actor_all runs X4's update of `controller` on its keyed word (the thread's word as actor_all gives it).
pub fn actor_all_nav_execute(controller: Address, time: f64) {
    actor_all_nav_execute_c(controller, time);
}

/// The session seed of one fixture draw (core/seed.h's actor_seed with stream 0 and detail 0).
pub fn actor_seed(domain: u64, tick: u64, actor: u32, calls: u64) -> u64 {
    actor_seed_c(domain, tick, actor, calls)
}

/// The game time of one gate step (core/tick.h).
pub fn step_dt() -> f64 {
    step_dt_c()
}

/// The snapshot sees fixture ship `actor`'s sample.
pub fn snapshot_nav_observe(actor: u32) {
    snapshot_nav_observe_c(actor);
}

/// The registry sees fixture ship `actor`'s sample.
pub fn registry_nav_observe(actor: u32) {
    registry_nav_observe_c(actor);
}

/// A Lua number names a ship's actor slot (registry).
pub fn actor_number_is_ship(actor: f64) -> bool {
    actor_number_is_ship_c(actor) != 0
}

/// C's nav_execute with a test's update, sample and word.
fn execute_c(
    original: Option<extern "C" fn(Opaque, f64)>,
    sample: *mut SampleCells,
    actor: c_uint,
    rng: *mut u64,
    object: Opaque,
    time: f64,
) {
    let sample = x4::c::refer(sample.cast_const()).expect("nav_execute: sample");
    update_apply::execute(
        original.expect("nav_execute: original"),
        sample,
        actor,
        Word::from_c(rng),
        object,
        time,
    );
}

x4::c_api! {
    module "determinism/navigation/nav" prefix x4nav;
    state {
        nav_samples: [SampleCells; ACTOR_CAPACITY] = STATE.samples;
        nav_installed: c_int = STATE.installed;
        nav_restored: c_int = STATE.restored;
        nav_seeded: c_int = STATE.seeded;
        nav_initial_refresh: c_int = STATE.initial_refresh;
        nav_initialized: [c_uint; ACTOR_CAPACITY] = STATE.initialized;
        nav_inits: c_uint = STATE.inits;
        nav_calls: u64 = STATE.calls;
        nav_failures: u64 = STATE.failures;
    }
    functions {
        fn nav_move(object: Opaque, time: f64) = update_apply::move_apply(object, time);
        fn nav_execute(original: Option<extern "C" fn(Opaque, f64)>, s: *mut SampleCells, actor: c_uint, rng: *mut u64,
            object: Opaque, time: f64) = execute_c(original, s, actor, rng, object, time);
        fn nav_swap(expected: *mut c_void, value: *mut c_void) -> c_int =
            flag(entry_install::entry_swap(Address::new(expected as usize), Address::new(value as usize)));
        fn nav_install(seed: c_int, initial_refresh: c_int) -> c_int = flag(entry_install::install(seed, initial_refresh));
        fn nav_restore() = entry_restore::restore();
    }
    lua {
        lua_nav = lua_export::nav;
    }
    imports {
        fn hook_code_c() -> Address = "(void *)nav_move";
        fn actor_component_c(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id_c(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn registry_observe_owner_c(controller: Address, offset: c_uint) =
            "registry_observe_owner(controller, offset, REGISTRY_NAV)";
        fn cadence_enter_c(controller: Address, time: f64, cadence: &mut CadenceSample) =
            "nav_cadence_enter(controller, time, cadence)";
        fn cadence_leave_c(controller: Address, cadence: &CadenceSample, other: c_uint, actor: c_uint) =
            "nav_cadence_leave(controller, cadence, other, actor)";
        fn actor_all_on_c() -> c_int = "actor_all_on()";
        fn actor_all_nav_execute_c(controller: Address, time: f64) =
            "actor_all_nav_execute((nav_fn)(X4P(NAV_MOVE)), controller, time, actor_all_tls_rng())";
        fn actor_seed_c(domain: u64, tick: u64, actor: c_uint, calls: u64) -> u64 =
            "actor_seed(domain, tick, actor, 0, calls, 0)";
        fn step_dt_c() -> f64 = "gate_step_dt()";
        fn snapshot_nav_observe_c(actor: c_uint) = "snapshot_nav_observe(actor, &nav_samples[actor - 1u])";
        fn registry_nav_observe_c(actor: c_uint) = "registry_nav_observe(actor, &nav_samples[actor - 1u])";
        fn actor_number_is_ship_c(actor: f64) -> c_int = "actor_number_is_ship(actor)";
    }
    constants {
        NAV_ENTRY = navigation_controller::proposed::site::VTABLE_UPDATE.rva;
        NAV_MOVE = navigation_controller::proposed::function::UPDATE.rva;
        ACTOR_CAPACITY = ACTOR_CAPACITY;
    }
    layouts {
        type nav_sample = SampleCells {
            tick: tick, calls: calls, time: time, deadline_before: deadline_before, deadline_after: deadline_after,
            rng_before: rng_before, rng_after: rng_after, initialized: initialized
        };
        type nav_cadence_sample = CadenceSample {
            time: time, params: params, probe: probe, params_on: params_on, probe_on: probe_on, valid: valid
        };
    }
}
