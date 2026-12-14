//! What the C unit sees of engine event while C code still reads it (tools/dev/rust_shell.py).
use x4::c::{Opaque, Volatile, c_char, c_int, c_uint};
use x4::{Address, CText};

use super::state::STATE;
use super::types::{NODES_MAX, PERIOD, REPAIR_AFTER, STUB};
use super::{lua_export, removals_apply, repairs_apply, ships_check, status_write, trees_walk};

/// The slot scope open on this thread (C's pstk_scope_slot; 0: none).
pub fn scope_slot() -> u32 {
    scope_slot_c()
}

/// This thread's game time into `now` (C's pnat_fn.time); false when the thread has none.
pub fn time_now(now: &mut f64) -> bool {
    time_now_c(now) != 0
}

/// X4's allocator as hot join's flight admit holds it (C's join_flight_alloc); NULL on failure.
pub fn flight_alloc(bytes: usize) -> Address {
    Address::new(flight_alloc_c(bytes) as usize)
}

/// EventSource::PostEvent of `event` on `source` due at `time`, immediate (C's join_evqt_post(..., 1)).
pub fn event_post(source: Address, event: Address, time: f64) {
    event_post_c(source.value() as *mut u8, event.value() as *mut u8, time, 1);
}

/// The engine refresh RNG is installed (C's erng_installed).
pub fn engine_rng_installed() -> bool {
    engine_rng_installed_c() != 0
}

/// The kept C part's install (C's eev_install).
pub fn install() -> bool {
    install_c() != 0
}

x4::c_api! {
    module "determinism/scripts/engine_event" prefix x4eev;
    state {
        eev_page: Address = STATE.page;
        eev_original: [u8; 5] = STATE.original;
        eev_patched: [u8; 5] = STATE.patched;
        eev_installed: c_int = STATE.installed;
        eev_why: CText = STATE.why;
        eev_kept: Volatile<i64> = STATE.kept;
        eev_removed: Volatile<i64> = STATE.removed;
        eev_ships: u64 = STATE.ships;
        eev_missing: u64 = STATE.missing;
        eev_posted: u64 = STATE.posted;
        eev_repair_tick: u64 = STATE.repair_tick;
        eev_passes: u64 = STATE.passes;
        eev_all: u64 = STATE.all;
        eev_us: u64 = STATE.us;
        eev_remove_test: Option<extern "C" fn(Opaque, c_int, f64)> = STATE.remove_test;
    }
    functions {
        fn eev_clear(source: Opaque, kind: c_int, before: f64, controller: *const u8) =
            removals_apply::removal_apply(source, kind, before, Address::new(controller as usize));
        fn eev_next(node: *mut u8) -> *mut u8 = match trees_walk::node_next(Address::new(node as usize)) {
            Some(next) => next.value() as *mut u8,
            None => core::ptr::null_mut(),
        };
        fn eev_pending(ship: *const u8) -> c_int =
            match ships_check::refresh_pending(Address::new(ship as usize)) {
                Some(true) => 1,
                Some(false) => 0,
                None => -1,
            };
        fn eev_bound(ship: *mut u8) -> c_int =
            x4::c::flag(ships_check::controller_bound(Address::new(ship as usize)));
        fn eev_repair(tick: u64, now: f64) = repairs_apply::repair_apply(tick, now);
        fn eev_pass(tick: u64, take: u64) = repairs_apply::pass_apply(tick, take);
        fn eev_status(out: *mut c_char, capacity: usize) -> c_int = {
            let mut row = x4::Row::continue_c(out, capacity);
            status_write::status_write(&mut row);
            row.end()
        };
    }
    lua {
        lua_engine_event = lua_export::engine_event;
    }
    imports {
        fn scope_slot_c() -> c_uint = "pstk_scope_slot";
        fn time_now_c(now: &mut f64) -> c_int = "pnat_fn.time(now)";
        fn flight_alloc_c(bytes: usize) -> *mut u8 = "join_flight_alloc(bytes)";
        fn event_post_c(source: *mut u8, event: *mut u8, time: f64, immediate: c_char) =
            "join_evqt_post(source, event, time, immediate)";
        fn engine_rng_installed_c() -> c_int = "erng_installed";
        fn install_c() -> c_int = "eev_install()";
    }
    constants {
        EEV_REPAIR_AFTER = REPAIR_AFTER;
        EEV_PERIOD = PERIOD;
        EEV_NODES_MAX = NODES_MAX;
        EEV_STUB = STUB;
    }
    c_includes {
        "determinism/scripts/engine_event/c_kept.h";
    }
}
