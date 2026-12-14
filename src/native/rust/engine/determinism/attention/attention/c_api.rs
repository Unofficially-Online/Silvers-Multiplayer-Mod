//! What the C unit sees of the attention timer while C code still reads it (tests, core/gate.c, the join code):
//! its C names mapped onto the Rust state and functions, and what it asks of its C neighbours.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::*;
use x4::data;
use x4::{Address, CText};

use super::state::STATE;
use super::types::*;
use super::{entry_install, fixture_apply, keys_find, lua_export, objects_apply, objects_arm, status_write};
use super::{refresh_resolve, timer_apply::Original};

/// The registry's ACTOR_CAPACITY (array lengths below are C's names).
const ACTOR_CAPACITY: usize = ACTOR_SLOTS;
/// C's ATTENTION_ALL_TABLE.
const ATTENTION_ALL_TABLE: usize = KEYS_MAX;
/// C's ATTENTION_ALL_UNMAPPED.
const ATTENTION_ALL_UNMAPPED: usize = UNMAPPED_MAX;

/// X4's timer function as C declares it (attention_fn): the object.
pub type TimerFn = extern "C" fn(Opaque);

/// The object C handed over, as an address (C's `void *self`).
fn object_of(object: Opaque) -> Address {
    Address::new(object.value())
}

/// X4's timer called on `object` through `timer` (C's `original(self)`).
pub fn timer_run(timer: TimerFn, object: Address) {
    timer(Opaque::of_value(object.value()))
}

/// The key table's answer in C's shape: 1 the key's first call, 0 seen before, -1 the table is full.
fn first_call_answer(first: Option<bool>) -> c_int {
    match first {
        Some(true) => 1,
        Some(false) => 0,
        None => -1,
    }
}

x4::c_api! {
    module "determinism/attention/attention" prefix x4att;
    state {
        attention_samples: [Sample; ACTOR_CAPACITY] = STATE.fixture.samples;
        attention_initialized: [c_uint; ACTOR_CAPACITY] = STATE.fixture.initialized;
        attention_inits: c_uint = STATE.fixture.inits;
        attention_calls: u64 = STATE.fixture.calls;
        attention_failures: u64 = STATE.failures;
        attention_original_word: u64 = STATE.entry.original_word;
        attention_patched_word: u64 = STATE.entry.patched_word;
        attention_installed: c_int = STATE.entry.installed;
        attention_restored: c_int = STATE.entry.restored;
        attention_seeded: c_int = STATE.entry.seeded;
        attention_initial: c_int = STATE.entry.initial;
        attention_all_table: [u64; ATTENTION_ALL_TABLE] = STATE.objects.keys;
        attention_all_count: c_uint = STATE.objects.key_count;
        attention_all_unmapped_table: [u64; ATTENTION_ALL_UNMAPPED] = STATE.objects.unmapped_ids;
        attention_all_unmapped_ids: c_uint = STATE.objects.unmapped_id_count;
        attention_all_armed: c_int = STATE.objects.armed;
        attention_all_stage: CText = STATE.objects.stage;
        attention_all_calls: u64 = STATE.objects.calls;
        attention_all_inits: u64 = STATE.objects.inits;
        attention_all_unmapped: u64 = STATE.objects.unmapped_calls;
        attention_all_first: u64 = STATE.objects.first_tick;
        attention_all_tick: u64 = STATE.objects.tick;
        attention_all_frame_calls: u64 = STATE.objects.frame_calls;
        attention_all_frame_inits: u64 = STATE.objects.frame_inits;
    }
    functions {
        #[hook] fn attention_refresh(object: Opaque) = refresh_resolve::refresh(object_of(object));
        fn attention_execute(original: Option<extern "C" fn(Opaque)>, s: *mut Sample, actor: c_uint, rng: *mut u64, object: Opaque, time: f64) =
            fixture_apply::execute(
                Original::of(original.expect("attention_execute original")),
                refer(s).expect("attention sample"),
                actor,
                Word::from_c(rng),
                object_of(object),
                time,
            );
        fn attention_all_apply(original: Option<extern "C" fn(Opaque)>, object: Opaque, rng: *mut u64, time: f64) =
            objects_apply::apply(
                Original::of(original.expect("attention_all_apply original")),
                object_of(object),
                Word::from_c(rng),
                time,
            );
        fn attention_all_first_call(key: u64) -> c_int = first_call_answer(keys_find::first_call(key));
        fn attention_all_arm() -> c_int = objects_arm::arm();
        fn attention_all_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::objects_status);
        fn attention_install(seed: c_int, initial: c_int) -> c_int = flag(entry_install::install(seed, initial));
        fn attention_swap(expected: u64, value: u64) -> c_int = flag(entry_install::swap(expected, value));
        fn attention_restore() = entry_install::restore();
    }
    lua {
        lua_attention_all = lua_export::attention_all;
        lua_attention_all_status = lua_export::attention_all_status;
        lua_attention = lua_export::attention;
    }
    imports {
        fn registry_observe(object: Address) = "registry_observe_object(object, REGISTRY_ATTENTION)";
        fn actor_seed(domain: u64, tick: u64, actor: c_uint, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "actor_seed(domain, tick, actor, stream, ordinal, detail)";
        fn lockstep_seed(domain: u64, tick: u64, actor: u64, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "lockstep_seed(domain, tick, actor, stream, ordinal, detail)";
        fn lockstep_mix(x: u64) -> u64 = "lockstep_mix(x)";
        fn world_identity_key(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn world_key_none() -> c_uint = "WORLD_KEY_NONE";
        fn step_dt() -> f64 = "gate_step_dt()";
        fn actor_component(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn actor_is_ship(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn accept_ui() -> c_int = "accept_ui()";
    }
    constants {
        ATTENTION_ENTRY = data::object::proposed::site::REFRESH_ATTENTION_ENTRY_SITE.rva;
        ATTENTION_DUE = data::object::ATTENTION_DUE;
        ATTENTION_ALL_DOMAIN = OBJECTS_DOMAIN;
        ATTENTION_ALL_TABLE = KEYS_MAX;
        ATTENTION_ALL_UNMAPPED = UNMAPPED_MAX;
        ACTOR_CAPACITY = ACTOR_SLOTS;
    }
    layouts {
        type attention_sample = Sample { tick: tick, calls: calls, time: time, before: before, after: after, due_before: due_before, due_after: due_after, level_before: level_before, level_after: level_after, initialized: initialized };
    }
}
