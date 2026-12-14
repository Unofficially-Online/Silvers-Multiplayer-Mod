//! What the C unit sees of island order while C code still reads it (tools/dev/rust_shell.py): the state
//! core/gate.c, contact_orient (the owner key) and the tests read and write, the functions they call, the sort
//! X4 calls through the stub, the Lua methods, and the C this module asks for (gate.c's frame state, the world
//! identities, the registry's actors, the motion watch, the CONSTRAINT trace kept in C, view_points'
//! compare-and-swap).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Volatile, flag, row};
use x4::hook::Code;
use x4::patch::{CodePage, CodeWriter};

use super::hook_arm::{arm, trace_arm};
use super::hook_restore::restore;
use super::lua_export;
use super::site_verify::{check, owned, site_rva};
use super::sort_hook::{sort, trace_actor};
use super::state::{STATE, SortFn};
use super::status_write::write_status;
use super::types::{ARRAY, POINT, POINTS, STOP_REASON, STRIDE, STUB_SIZE};

/// Our sort's address the stub jumps to (C's `(void *)iorder_sort`).
pub fn sort_address() -> usize {
    Code::of::<SortFn>(c_functions::iorder_sort).address().value()
}

/// One write session over the stub page (the core's: protect, write, protect back, flush).
pub fn write_page(page: Address, body: impl FnOnce(&mut CodeWriter<STUB_SIZE>) -> bool) -> bool {
    CodePage::<STUB_SIZE>::from_c(page.as_c()).is_some_and(|page| page.write(body))
}

/// The call's rel32 `expected` swapped for `value` by view_points' compare-and-swap; whether it was there
/// (C's iorder_cas).
pub fn swap_rel(expected: i32, value: i32) -> bool {
    let (expected, value) = (expected.to_le_bytes(), value.to_le_bytes());
    view_cas_bytes(site_rva() + 1, expected.as_ptr(), value.as_ptr(), 4) != 0
}

/// The portable key of a runtime ID: saved, else created, else 0 (world_identity_key; its class is not used).
pub fn identity_key(runtime: u64) -> u64 {
    let mut klass: c_uint = 0;
    world_identity_key(runtime, &mut klass)
}

/// An address C passed.
fn at(pointer: *const u8) -> Address {
    Address::new(pointer as usize)
}

x4::c_api! {
    module "determinism/physics/island_order" prefix x4iorder;
    state {
        iorder_stub: *mut u8 = STATE.stub;
        iorder_installed: c_int = STATE.installed;
        iorder_restored: c_int = STATE.restored;
        iorder_rekey: c_int = STATE.rekey;
        iorder_stage: *const c_char = STATE.stage;
        iorder_failures: Volatile<i64> = STATE.failures;
        iorder_sorts: u64 = STATE.sorts;
        iorder_constraints: u64 = STATE.constraints;
        iorder_unkeyed: u64 = STATE.unkeyed;
        iorder_ties: u64 = STATE.ties;
        iorder_pointerish: u64 = STATE.pointerish;
        iorder_badcount: u64 = STATE.badcount;
        iorder_owner_key: Option<extern "C" fn(u64) -> u64> = STATE.owner_key;
        iorder_original: Option<extern "C" fn(*mut u32, *mut u32, *mut c_void)> = STATE.original;
    }
    functions {
        #[hook] fn iorder_sort(begin: *mut u32, end: *mut u32, manager: *mut c_void) = sort(begin, end, manager);
        fn iorder_trace_actor(body: *const u8) -> c_uint = trace_actor(at(body));
        fn iorder_arm() -> c_int = flag(arm());
        fn iorder_trace_arm() -> c_int = flag(trace_arm());
        fn iorder_owned() -> c_int = flag(owned());
        fn iorder_check() -> c_int = flag(check());
        fn iorder_restore() = restore();
        fn iorder_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, write_status);
    }
    lua {
        lua_island_order = lua_export::island_order;
        lua_island_order_status = lua_export::island_order_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn boot_phase() -> c_int = "boot_phase";
        fn boot_mode() -> c_int = "boot_mode";
        fn accept_ui() -> c_int = "accept_ui()";
        fn identities_installed() -> c_int = "world_identity_installed";
        fn world_identity_key(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn view_cas_bytes(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int = "view_cas_bytes(rva, expected, value, n)";
        fn trace_on() -> c_int = "ctrace_on";
        fn trace_capture(begin: *mut u32, end: *mut u32, array: *mut u8, tick: u64) = "ctrace_capture(begin, end, array, tick)";
        fn trace_failed() = "(void)InterlockedIncrement64(&ctrace_failures)";
        fn trace_failures() -> i64 = "InterlockedCompareExchange64(&ctrace_failures, 0, 0)";
        fn trace_start() = "(void)(ctrace_actor = iorder_trace_actor, ctrace_on = 1)";
        fn trace_stop() = "(void)(ctrace_on = 0)";
        fn actor_capacity() -> c_uint = "ACTOR_CAPACITY";
        fn actor_component(i: c_uint) -> usize = "(uintptr_t)actor_components[i]";
        fn actor_id(i: c_uint) -> u64 = "actor_ids[i]";
        fn motion_watch_count() -> c_uint = "motion_watch_count";
        fn motion_watch_max() -> c_uint = "MOTION_WATCH_MAX";
        fn motion_watch_saved(k: c_uint) -> u64 = "motion_watch_saved[k]";
    }
    constants {
        IORDER_STRIDE = STRIDE;
        IORDER_ARRAY = ARRAY;
        IORDER_POINTS = POINTS;
        IORDER_POINT = POINT;
        IORDER_STUB_SIZE = STUB_SIZE;
        IORDER_STOP_REASON = STOP_REASON;
    }
}
