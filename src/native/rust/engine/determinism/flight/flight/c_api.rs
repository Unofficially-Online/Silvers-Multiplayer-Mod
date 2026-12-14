//! What the C unit sees of flight while C code still reads it (core/gate.c, the registry, the snapshot
//! fixture, creation_rng, the thunk recipe, fit_trace_win, path_transforms, the tests): its C names mapped
//! onto the Rust state and functions, the update's thread-locals, and what it asks of its C neighbours (the
//! registry, actor_all, path_transforms' dock note, the diagnostic's observer, which stays C's: c_shared.h).
#![allow(clippy::not_unsafe_ptr_arg_deref, clippy::too_many_arguments)]
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Opaque, Volatile, Word, flag, refer};
use x4::data::steering_flight_control_model as steering;
use x4::{Address, Row};

use super::state::STATE;
use super::types::*;
use super::{
    avoidance_read, entry_patch, faults_log, identity_check, lua_export, model_init, register, update_key,
};

/// The registry's ACTOR_CAPACITY (array lengths below are C's names).
const ACTOR_CAPACITY: usize = ACTOR_SLOTS;
/// C's FLIGHT_FAULT_SITES by its C name (an array length).
const FLIGHT_FAULT_SITES: usize = FAULT_SITES;
/// C's FLIGHT_FAULT_RING by its C name (an array length).
const FLIGHT_FAULT_RING: usize = FAULT_RING;

/// The component in actor slot `slot` (0-based), NULL when empty (registry's actor_components).
pub fn actor_component(slot: u32) -> Address {
    actor_component_c(slot)
}

/// The runtime ID actor slot `slot` (0-based) was filled with (registry's actor_ids).
pub fn actor_id(slot: u32) -> u64 {
    actor_id_c(slot)
}

/// Actor `actor` (1-based) is a fixture ship (registry).
pub fn actor_is_ship(actor: u32) -> bool {
    actor_is_ship_c(actor) != 0
}

/// Our update's address, as C's `(void *)flight_update` (the entry holds it while installed).
pub fn hook_address() -> Address {
    hook_address_c()
}

/// An address C handed over.
fn at(pointer: Opaque) -> Address {
    Address::new(pointer.value())
}

/// A test's sample (or the table's) by its C pointer.
fn sample_of(s: *mut Sample) -> &'static Sample {
    refer(s).expect("flight sample")
}

/// X4's draw, or a test's, by its C pointer.
fn random_of(random: Option<RandomFn>) -> RandomFn {
    random.expect("flight random")
}

/// C's flight_sample_for: the sample, `*actor` set, or NULL.
fn sample_for_c(model: Opaque, actor: *mut c_uint) -> *mut Sample {
    match identity_check::sample_for(at(model)) {
        Some((sample, number)) => {
            if let Some(out) = Word::from_c(actor) {
                out.set(number);
            }
            (sample as *const Sample).cast_mut()
        }
        None => core::ptr::null_mut(),
    }
}

/// C's flight_fault_row(index, out, capacity).
fn fault_row_c(index: u64, out: *mut c_char, capacity: usize) -> c_int {
    let mut row = Row::begin_c(out, capacity);
    faults_log::fault_row(index, &mut row)
}

/// C's flight_fault_status(out, capacity).
fn fault_status_c(out: *mut c_char, capacity: usize) -> c_int {
    let mut row = Row::begin_c(out, capacity);
    faults_log::status(&mut row)
}

x4::c_api! {
    module "determinism/flight/flight" prefix x4flight;
    state {
        flight_samples: [Sample; ACTOR_CAPACITY] = STATE.samples;
        flight_installed: c_int = STATE.installed;
        flight_restored: c_int = STATE.restored;
        flight_seeded: c_int = STATE.seeded;
        flight_full: c_int = STATE.full;
        flight_avoidance_refresh: c_int = STATE.avoidance_refresh;
        flight_initial: c_int = STATE.initial;
        flight_calls: u64 = STATE.calls;
        flight_failures: u64 = STATE.failures;
        flight_refreshes: u64 = STATE.refreshes;
        flight_inits: u64 = STATE.inits;
        flight_avoidance_truncated: u64 = STATE.avoidance_truncated;
        flight_steer_seq: Volatile<i64> = STATE.steer_seq;
        flight_ctor_original_word: u64 = STATE.ctor_original_word;
        flight_ctor_patched_word: u64 = STATE.ctor_patched_word;
        flight_ctor_calls: u64 = STATE.ctor_calls;
        flight_registration_inits: u64 = STATE.registration_inits;
        flight_ctor_installed: c_int = STATE.ctor_installed;
        flight_ctor_restored: c_int = STATE.ctor_restored;
        flight_fault_ring: [FaultRow; FLIGHT_FAULT_RING] = STATE.fault_ring;
        flight_fault_counts: [Volatile<i64>; FLIGHT_FAULT_SITES] = STATE.fault_counts;
        flight_fault_rows: Volatile<i64> = STATE.fault_rows;
        flight_wander_starts: Volatile<i64> = STATE.wander_starts;
        flight_registration_kept: c_uint = STATE.registration_kept;
    }
    functions {
        #[hook] fn flight_update(model: Opaque, slot: Opaque, dt: f32, time: f64, cheap: u8, player: u8) =
            update_key::update(model, slot, dt, time, cheap, player);
        #[hook] fn flight_construct(model: Opaque, agent: Opaque) -> Opaque =
            model_init::construct(model, agent);
        fn flight_execute(
            original: Option<extern "C" fn(Opaque, Opaque, f32, f64, u8, u8)>,
            s: *mut Sample,
            actor: c_uint,
            rng: *mut u64,
            model: Opaque,
            slot: Opaque,
            dt: f32,
            time: f64,
            cheap: u8,
            player: u8
        ) = update_key::execute(
            original.expect("flight_execute original"),
            sample_of(s),
            actor,
            Word::from_c(rng),
            model,
            slot,
            dt,
            time,
            cheap,
            player,
        );
        fn flight_seed(tick: u64, actor: c_uint, ordinal: u64) -> u64 =
            update_key::seed(tick, actor, ordinal);
        fn flight_swap(expected: *mut c_void, value: *mut c_void) -> c_int = flag(entry_patch::swap(
            Address::new(expected as usize), Address::new(value as usize)));
        fn flight_ctor_swap(expected: u64, value: u64) -> c_int =
            flag(entry_patch::ctor_swap(expected, value));
        fn flight_install(seed: c_int, full: c_int, refresh: c_int, initial: c_int) -> c_int =
            flag(entry_patch::install(seed, full, refresh, initial));
        fn flight_restore() = entry_patch::restore();
        fn flight_register_with(actor: c_uint, slots: Address, init: c_int) -> c_int =
            flag(register::register_with(actor, slots, init != 0));
        fn flight_register(actor: c_uint, slots: Address) -> c_int =
            flag(register::register_with(actor, slots, true));
        fn flight_fault(site: c_uint, actor: c_uint, other: u64, fatal: c_int) =
            faults_log::fault(site, actor, other, fatal != 0);
        fn flight_fault_reset() = faults_log::reset();
        fn flight_fault_row(index: u64, out: *mut c_char, capacity: usize) -> c_int =
            fault_row_c(index, out, capacity);
        fn flight_fault_status(out: *mut c_char, capacity: usize) -> c_int = fault_status_c(out, capacity);
        fn flight_sample_for(model: Opaque, actor: *mut c_uint) -> *mut Sample = sample_for_c(model, actor);
        fn flight_wander_start(model: Address) = model_init::wander_start(model);
        fn flight_init_model(random: Option<extern "C" fn(*mut u64, f32) -> f32>, s: *mut Sample,
            actor: c_uint, model: Address) =
            model_init::init_model(random_of(random), sample_of(s), actor, model);
        fn flight_init_generation(random: Option<extern "C" fn(*mut u64, f32) -> f32>, s: *mut Sample,
            actor: c_uint, model: Address) =
            model_init::init_generation(random_of(random), sample_of(s), actor, model);
        fn flight_construct_observe(random: Option<extern "C" fn(*mut u64, f32) -> f32>, result: Opaque,
            model: Opaque, agent: Opaque) =
            model_init::construct_observe(random_of(random), at(result), at(model), at(agent));
        fn flight_read_avoidance(s: *mut Sample, model: *const u8, phase: c_uint) -> c_int =
            flag(avoidance_read::read_avoidance(sample_of(s), Address::new(model as usize), phase));
    }
    lua {
        lua_flight = lua_export::flight;
        lua_avoidance = lua_export::avoidance;
        lua_nav_probes = lua_export::nav_probes;
        lua_flight_faults = lua_export::flight_faults;
        lua_flight_fault_row = lua_export::flight_fault_row;
    }
    imports {
        fn hook_address_c() -> Address = "(unsigned char *)(void *)flight_update";
        fn actor_component_c(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id_c(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn actor_is_ship_c(actor: c_uint) -> c_int = "actor_is_ship(actor)";
        fn actor_number_is_ship(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn actor_seed(domain: u64, tick: u64, actor: c_uint, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "actor_seed(domain, tick, actor, stream, ordinal, detail)";
        fn registry_is_observing() -> c_int = "registry_is_observing()";
        fn registry_observe_owner(agent: Address) =
            "registry_observe_owner(agent, X4_OFF_NAVIGATION_AGENT_COMPONENT, REGISTRY_FLIGHT)";
        fn all_on() -> c_int = "actor_all_on()";
        fn all_tls_rng() -> *mut u64 = "actor_all_tls_rng()";
        fn all_execute(
            original: usize,
            model: Opaque,
            slot: Opaque,
            dt: f32,
            time: f64,
            cheap: u8,
            player: u8,
            rng: *mut u64
        ) = "actor_all_flight_execute((flight_fn)original, model, slot, dt, time, cheap, player, rng)";
        fn ptf_gate_note(model: Address, time: f64, cheap: u8) = "ptf_gate_note(model, time, cheap)";
        fn observer() -> usize = "(uintptr_t)flight_step_observer";
    }
    c_vars {
        #[thread_own] flight_current_model: *mut c_void = "flight_current_model";
        #[thread_own] flight_current_slot: *mut c_void = "flight_current_slot";
    }
    constants {
        ACTOR_CAPACITY = ACTOR_SLOTS;
        FLIGHT_ENTRY = steering::proposed::site::VTABLE_UPDATE.rva;
        FLIGHT_UPDATE = steering::function::STEP.rva;
        FLIGHT_CTOR = steering::proposed::site::CONSTRUCT.rva;
        FLIGHT_OBSTACLES = OBSTACLES;
        FLIGHT_FAULT_SITES = FAULT_SITES;
        FLIGHT_FAULT_ROWS_PER_SITE = FAULT_ROWS_PER_SITE;
        FLIGHT_FAULT_RING = FAULT_RING;
        FLIGHT_FAULT_STALE_AGENT = FAULT_STALE_AGENT;
        FLIGHT_FAULT_STALE_MODEL = FAULT_STALE_MODEL;
        FLIGHT_FAULT_AVOIDANCE_BEFORE = FAULT_AVOIDANCE_BEFORE;
        FLIGHT_FAULT_AVOIDANCE_AFTER = FAULT_AVOIDANCE_AFTER;
        FLIGHT_FAULT_CONSTRUCT = FAULT_CONSTRUCT;
        FLIGHT_FAULT_UNWIND = FAULT_UNWIND;
        FLIGHT_WANDER = steering::WANDER_ANGLES;
    }
    layouts {
        type flight_sample = Sample {
            model: model, agent: agent, tick: tick, calls: calls, cheap: cheap, applied_cheap: applied_cheap,
            rng_before: rng_before, rng_after: rng_after, dt: dt, before: before, after: after,
            model_before: model_before, agent_limits: agent_limits, slot_before: slot_before,
            params_before: params_before, avoidance_time: avoidance_time, avoidance_count: avoidance_count,
            avoidance: avoidance, behaviour_rva: behaviour_rva, initialized_model: initialized_model,
            init_generation: init_generation, time_bits: time_bits, tls_time: tls_time, tls_view: tls_view,
            last_cheap: last_cheap, last_player: last_player, seq_in: seq_in, seq_out: seq_out,
            slot_rel: slot_rel, thread: thread, bank_read: bank_read, bank_write: bank_write,
        };
        type flight_fault_row_t = FaultRow {
            ready: ready, tick: tick, other: other, site: site, actor: actor, fatal: fatal,
        };
    }
}
