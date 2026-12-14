//! What the C unit sees of dock store while C code still reads it (tools/dev/rust_shell.py): the state the gate
//! and the tests read and write, the rules X4 calls through the trampolines, the functions the gate and the tests
//! call, the Lua methods, and the C this module asks for (gate.c's frame state, the kept call table and pins, the
//! tests' hooks, the pilot slots, view_points' compare-and-swap).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Volatile, flag, row, slice_mut};

use super::call_bytes::original;
use super::calls_install::{check, install, uninstall};
use super::lua_export;
use super::rule_answer::answer;
use super::state::{Refusal, STATE};
use super::status_write::write_status;
use super::types::{ABOARD, CALL_BYTES, DEPTH, LAST, PAD, PAGE, SITES, SLOT_ROWS, STOP_REASON, TRAMP, WHYS};

/// The reasons, under the C enum name the refusal counters are spelled with.
const DKS_WHYS: usize = WHYS;
/// The slot rows, under the C macro name the slot counters are spelled with.
const DKS_SLOT_ROWS: usize = SLOT_ROWS;

/// X4's rule and ours: (container, ship, three flags) -> may the docked ship go into storage.
pub type RuleFn = extern "C" fn(*mut c_void, *mut c_void, u8, u8, u8) -> u8;

/// Call `i`'s 9.00 RVA (the kept table).
pub fn site_rva(i: usize) -> u32 {
    site_rva_c(i as c_uint)
}

/// Call `i` is one of the two pad searches (its trampoline is the second).
pub fn site_pick(i: usize) -> usize {
    site_pick_c(i as c_uint) as usize
}

/// X4's answer (or the tests' stand-in) for the ship.
pub fn may(container: *mut c_void, ship: *mut c_void, flags: [u8; 3]) -> u8 {
    may_c(container, ship, flags[0], flags[1], flags[2])
}

/// Pilot slot `k`'s player object (the tests' stand-in when set).
pub fn player(k: u32) -> Address {
    player_c(k)
}

/// Pilot slot `k`'s walking controller, slots 2 and up (the tests' stand-in when set); NULL when none.
pub fn walker(k: u32) -> Address {
    walker_c(k)
}

/// The X4 pins of the rule's reads and each call still X4's call of the rule (kept C, dks_pins).
pub fn pins() -> bool {
    pins_c() != 0
}

/// `expected` at a 9.00 RVA swapped for `value` by view_points' compare-and-swap; whether it was there.
pub fn swap_bytes(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    view_cas_bytes(rva, expected.as_ptr(), value.as_ptr(), expected.len() as c_uint) != 0
}

/// Call `i` as X4 has it into C's `out` (five bytes).
fn original_c(i: c_uint, out: *mut u8) {
    slice_mut(out, CALL_BYTES).copy_from_slice(&original(i as usize));
}

x4::c_api! {
    module "determinism/flight/dock_store" prefix x4dks;
    state {
        dks_installed: c_int = STATE.installed;
        dks_observe: c_int = STATE.observe;
        dks_why: *const c_char = STATE.why;
        dks_check_why: *const c_char = STATE.check_why;
        dks_page: *mut u8 = STATE.page;
        dks_patched: [[u8; 5]; 9] = STATE.patched; // DKS_SITES: a C macro of the kept table, after the shell
        dks_calls: Volatile<i64> = STATE.calls;
        dks_allowed: Volatile<i64> = STATE.allowed;
        dks_refused: [Volatile<i64>; DKS_WHYS] = STATE.refused;
        dks_slots: [Volatile<i64>; DKS_SLOT_ROWS] = STATE.slots;
        dks_first: Refusal = STATE.first;
        dks_last: Refusal = STATE.last;
    }
    functions {
        #[hook] fn dks_rule_any(container: *mut c_void, ship: *mut c_void, a: u8, b: u8, c: u8) -> u8 =
            answer(false, container, ship, [a, b, c]);
        #[hook] fn dks_rule_pick(container: *mut c_void, ship: *mut c_void, a: u8, b: u8, c: u8) -> u8 =
            answer(true, container, ship, [a, b, c]);
        fn dks_original(i: c_uint, out: *mut u8) = original_c(i, out);
        fn dks_install() -> c_int = flag(install());
        fn dks_uninstall() = uninstall();
        fn dks_check() -> c_int = flag(check());
        fn dks_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, write_status);
    }
    lua {
        lua_dock_store = lua_export::dock_store;
        lua_dock_store_status = lua_export::dock_store_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn boot_phase() -> c_int = "boot_phase";
        fn boot_mode() -> c_int = "boot_mode";
        fn accept_ui() -> c_int = "accept_ui()";
        fn pilot_slots() -> c_uint = "PILOT_SLOTS";
        fn view_cas_bytes(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int = "view_cas_bytes(rva, expected, value, n)";
        fn site_rva_c(i: c_uint) -> c_uint = "dks_sites[i].rva";
        fn site_pick_c(i: c_uint) -> c_uint = "dks_sites[i].pick";
        fn pins_c() -> c_int = "dks_pins()";
        fn may_address() -> Address = "X4P(DKS_MAY)";
        fn may_c(container: *mut c_void, ship: *mut c_void, a: u8, b: u8, c: u8) -> u8 = "(dks_may_test ? dks_may_test : (dks_may_fn)(void *)(X4P(DKS_MAY)))(container, ship, a, b, c)";
        fn player_c(k: c_uint) -> Address = "dks_player_test ? dks_player_test(k) : k == 1 ? pslot_p1 : pslots[k].player";
        fn walker_c(k: c_uint) -> Address = "k < 2 ? NULL : dks_fpc_test ? dks_fpc_test(k) : pfslot_walking_fpc(k)";
        fn slot_ship(k: c_uint) -> Address = "pslots[k].ship";
        fn slot_runtime(k: c_uint) -> u64 = "pslots[k].runtime";
    }
    constants {
        DKS_STOP_REASON = STOP_REASON;
        DKS_PAGE = PAGE;
        DKS_TRAMP = TRAMP;
        DKS_DEPTH = DEPTH;
        DKS_ABOARD = ABOARD;
        DKS_PAD = PAD;
        DKS_LAST = LAST;
        DKS_WHYS = WHYS;
        DKS_SLOT_ROWS = SLOT_ROWS;
        DKS_SITES = SITES;
    }
    layouts {
        type dks_refusal = Refusal { why: why, slot: slot, tick: tick };
    }
    c_includes {
        "determinism/flight/dock_store/c_kept.h";
        "determinism/flight/dock_store/c_kept_pins.h";
    }
}
