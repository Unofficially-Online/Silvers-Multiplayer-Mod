//! What the C unit sees of spline flight while C code still reads it (core/gate.c, the registry, the snapshot
//! fixture, the motion watch, the join's module list, the tests): its C names mapped onto the Rust state and
//! functions, and what it asks of its C neighbours (the registry, the Agent update's fixture samples, the
//! motion watch's request rows, the gate's path options). The spline phase's flag stays C's (c_shared.h).
#![allow(clippy::not_unsafe_ptr_arg_deref, clippy::type_complexity)]
use core::ffi::{c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Opaque, flag, put, refer, slice_mut};
use x4::data::spline_flight_control_model;

use super::state::STATE;
use super::types::{ACTOR_SLOTS, FlightFn, Front, JOIN_ALL_TIMEOUT_MS, PROGRESS_WORDS, Sample, Watch};
use super::{census_read, hook_install, lua_export, requests_read, route_join, update_wrap};

/// The registry's ACTOR_CAPACITY (array lengths below are C's names).
const ACTOR_CAPACITY: usize = ACTOR_SLOTS;

/// The address the entry holds while installed: the hook's export, as C's `(void *)spline_update`.
pub fn hook_address() -> Address {
    hook_address_c()
}

/// A C pointer as an address.
fn at(pointer: Opaque) -> Address {
    Address::new(pointer.value())
}

/// The sample C hands over (a C test's own, or one of ours).
fn sample(s: *mut Sample) -> &'static Sample {
    refer(s).expect("spline sample")
}

/// The update C hands over (X4's, or a C test's stand-in).
fn original_of(f: Option<FlightFn>) -> FlightFn {
    f.expect("spline original")
}

x4::c_api! {
    module "determinism/flight/spline" prefix x4spline;
    state {
        spline_samples: [Sample; ACTOR_CAPACITY] = STATE.samples;
        spline_installed: c_int = STATE.installed;
        spline_restored: c_int = STATE.restored;
        spline_refresh: c_int = STATE.refresh;
        spline_join: c_int = STATE.join;
        spline_calls: u64 = STATE.calls;
        spline_failures: u64 = STATE.failures;
        spline_refreshes: u64 = STATE.refreshes;
        spline_joins: u64 = STATE.fixture.joins;
        spline_waits: u64 = STATE.fixture.waits;
        spline_timeouts: u64 = STATE.fixture.timeouts;
        spline_join_all: c_int = STATE.join_all;
        spline_all_joins: u64 = STATE.all.joins;
        spline_all_waits: u64 = STATE.all.waits;
        spline_all_timeouts: u64 = STATE.all.timeouts;
        spline_all_failures: u64 = STATE.all_failures;
    }
    functions {
        #[hook] fn spline_update(model: Opaque, slot: Opaque, dt: f32, time: f64, cheap: u8, player: u8) =
            update_wrap::update(at(model), at(slot), dt, time, cheap, player);
        fn spline_front(model: Opaque, f: *mut Front) -> c_int = {
            let (ok, front) = requests_read::front(at(model));
            put(f, front);
            flag(ok)
        };
        fn spline_pending(s: *mut Sample, model: Opaque, phase: c_uint) -> c_int =
            flag(requests_read::pending(sample(s), at(model), phase as usize));
        fn spline_join_pending(s: *mut Sample, model: Opaque, timeout: c_uint) -> c_int =
            flag(route_join::join_pending(sample(s), at(model), timeout));
        fn spline_state(model: Opaque, agent: Opaque, values: *mut u32) -> c_int =
            flag(census_read::census_state(at(model), at(agent), slice_mut(values, PROGRESS_WORDS)));
        fn spline_observe(
            original: Option<extern "C" fn(Opaque, Opaque, f32, f64, u8, u8)>,
            s: *mut Sample,
            model: Opaque,
            agent: Opaque,
            slot: Opaque,
            dt: f32,
            time: f64,
            cheap: u8,
            player: u8
        ) = update_wrap::observe(
            original_of(original), sample(s), at(model), at(agent), at(slot), dt, time, cheap, player,
        );
        fn spline_other(
            original: Option<extern "C" fn(Opaque, Opaque, f32, f64, u8, u8)>,
            model: Opaque,
            slot: Opaque,
            dt: f32,
            time: f64,
            cheap: u8,
            player: u8,
            gated: c_int,
            timeout: c_uint
        ) = update_wrap::other(
            original_of(original), at(model), at(slot), dt, time, cheap, player, gated != 0, timeout,
        );
        fn spline_join_all_arm() -> c_int = flag(hook_install::join_all_arm());
        fn spline_swap(expected: *mut c_void, value: *mut c_void) -> c_int = flag(hook_install::swap(
            Address::new(expected as usize), Address::new(value as usize)));
        fn spline_install(refresh: c_int, join: c_int) -> c_int = flag(hook_install::install(refresh, join));
        fn spline_restore() = hook_install::restore();
    }
    lua {
        lua_spline_join_all = lua_export::spline_join_all;
        lua_spline = lua_export::spline;
    }
    imports {
        fn hook_address_c() -> Address = "(unsigned char *)(void *)spline_update";
        fn registry_is_observing() -> c_int = "registry_is_observing()";
        fn registry_observe_owner(agent: Address) =
            "registry_observe_owner(agent, X4_OFF_NAVIGATION_AGENT_COMPONENT, REGISTRY_SPLINE)";
        fn fixture_agent(index: c_uint) -> Address = "(unsigned char *)agent_samples[index].agent";
        fn agent_identity(index: c_uint, agent: Address) -> c_int = "agent_identity(index, agent)";
        fn agent_installed() -> c_int = "agent_installed";
        fn agent_full() -> c_int = "agent_full";
        fn path_options() -> c_uint = "path_options";
        fn motion_spline_begin(model: Address, cheap: u8, w: &mut Watch) -> c_int =
            "motion_spline_begin(model, cheap, w)";
        fn motion_spline_seen(model: Address, w: &mut Watch) = "motion_spline_seen(model, w)";
        fn motion_spline_end(model: Address, w: &mut Watch) = "motion_spline_end(model, w)";
        fn actor_number_is_ship(actor: f64) -> c_int = "actor_number_is_ship(actor)";
    }
    c_vars {
        scw_phase_on: c_int = "scw_phase_on";
    }
    constants {
        ACTOR_CAPACITY = ACTOR_SLOTS;
        SPLINE_ENTRY = spline_flight_control_model::site::VTABLE_UPDATE.rva;
        SPLINE_UPDATE = spline_flight_control_model::function::UPDATE.rva;
        SPLINE_JOIN_ALL_TIMEOUT = JOIN_ALL_TIMEOUT_MS;
    }
    layouts {
        type spline_sample = Sample {
            tick: tick, calls: calls, time: time, cheap: cheap, applied_cheap: applied_cheap, player: player,
            waited: waited, dt: dt, model: model, slot: slot, params: params, pending_count: pending_count,
            pending_status: pending_status, pending_flags: pending_flags,
        };
        type spline_front_t = Front { count: count, status: status, flags: flags, front: front };
        type spline_watch_t = Watch {
            slot: slot, count_in: count_in, status: status, flags: flags, points: points, result: result,
            ordinal: ordinal, cheap: cheap, waited: waited,
        };
    }
}
