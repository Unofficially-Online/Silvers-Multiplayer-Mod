//! What the C unit sees of the Agent update while C code still reads it (tests, core/gate.c, the registry,
//! the snapshot fixture, spline, path_parallel, actor_all): its C names mapped onto the Rust state and
//! functions, and what it asks of its C neighbours (the registry, actor_all's stream and thread-local depth,
//! the stock slots).
use core::ffi::{c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Opaque, Word, flag, refer};
use x4::data::pathing_manager::proposed::site::UPDATE_BATCH_CALL_AGENT;

use super::state::STATE;
use super::types::{ACTOR_SLOTS, Sample};
use super::{call_swap, lua_export, params_apply, ship_identify, update_key, update_wrap};

/// The registry's ACTOR_CAPACITY (array lengths below are C's names).
const ACTOR_CAPACITY: usize = ACTOR_SLOTS;

/// This thread's open agent scopes (actor_all's C thread-local).
pub fn depth() -> u32 {
    depth_c()
}

/// Set this thread's open agent scopes.
pub fn set_depth(depth: u32) {
    set_depth_c(depth);
}

x4::c_api! {
    module "determinism/navigation/agent" prefix x4agt;
    state {
        agent_samples: [Sample; ACTOR_CAPACITY] = STATE.samples;
        agent_original_rel: i32 = STATE.patch.original_rel;
        agent_patched_rel: i32 = STATE.patch.patched_rel;
        agent_installed: c_int = STATE.patch.installed;
        agent_restored: c_int = STATE.patch.restored;
        agent_seeded: c_int = STATE.patch.seeded;
        agent_full: c_int = STATE.patch.full;
        agent_calls: u64 = STATE.calls;
        agent_failures: u64 = STATE.failures;
        params_enabled: c_int = STATE.params.enabled;
        params_done: [c_uint; ACTOR_CAPACITY] = STATE.params.done;
        params_calls: c_uint = STATE.params.calls;
        params_kept: c_uint = STATE.params.kept;
    }
    functions {
        #[hook] fn agent_update(agent: Opaque, commands: Opaque, dt: f32, time: f64, cheap: u8) =
            update_wrap::update(agent, commands, dt, time, cheap);
        fn agent_execute(
            original: Option<extern "C" fn(Opaque, Opaque, f32, f64, u8)>,
            s: *mut Sample,
            actor: c_uint,
            rng: *mut u64,
            agent: Opaque,
            commands: Opaque,
            dt: f32,
            time: f64,
            cheap: u8
        ) =
            update_key::execute(
                original.expect("agent_execute original"),
                refer(s).expect("agent sample"),
                actor,
                Word::from_c(rng),
                agent,
                commands,
                dt,
                time,
                cheap,
            );
        fn agent_identity(index: c_uint, agent: Opaque) -> c_int =
            flag(ship_identify::identify(index, Address::new(agent.value())));
        fn agent_swap(expected: i32, value: i32) -> c_int = flag(call_swap::swap(expected, value));
        fn agent_install(seed: c_int, full: c_int) -> c_int = flag(call_swap::install(seed, full));
        fn agent_restore() = call_swap::restore();
        fn params_once(
            original: Option<extern "C" fn(Opaque, Opaque, u8)>,
            actor: c_uint,
            controller: Opaque,
            destination: Opaque
        ) -> c_int =
            flag(params_apply::once(original.expect("params original"), actor, controller, destination));
        fn params_keep(actor: c_uint) -> c_int = flag(params_apply::keep(actor));
    }
    lua {
        lua_agent = lua_export::agent;
    }
    imports {
        fn registry_observe(agent: Address) =
            "registry_observe_owner(agent, X4_OFF_NAVIGATION_AGENT_COMPONENT, REGISTRY_AGENT)";
        fn actor_seed(domain: u64, tick: u64, actor: c_uint, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "actor_seed(domain, tick, actor, stream, ordinal, detail)";
        fn actor_component(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn ship_actor(actor: c_uint) -> c_int = "actor_is_ship(actor)";
        fn ship_number(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn vtable_is_copy(vtable: usize) -> c_int = "pslot_vtable_is_copy(vtable)";
        fn depth_c() -> c_uint = "actor_all_agent_depth";
        fn set_depth_c(depth: c_uint) = "(void)(actor_all_agent_depth = depth)";
        fn all_on() -> c_int = "actor_all_on()";
        fn all_tls_rng() -> *mut u64 = "actor_all_tls_rng()";
        fn all_execute(
            original: usize,
            agent: Opaque,
            commands: Opaque,
            dt: f32,
            time: f64,
            cheap: u8,
            rng: *mut u64
        ) = "actor_all_agent_execute((actor_all_agent_fn)original, agent, commands, dt, time, cheap, rng)";
    }
    c_vars {
        #[thread_own] agent_current: *mut c_void = "agent_current";
    }
    constants {
        AGENT_REL = UPDATE_BATCH_CALL_AGENT.rva;
        ACTOR_CAPACITY = ACTOR_SLOTS;
    }
    layouts {
        type agent_sample = Sample {
            agent: agent, tick: tick, calls: calls, cheap: cheap, applied_cheap: applied_cheap,
            rng_before: rng_before, rng_after: rng_after, time: time, tls_time: tls_time, dt: dt,
            tls_view: tls_view, limits_before: limits_before, limits_after: limits_after,
        };
    }
}
