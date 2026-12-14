//! What the C unit sees of the undock screen while C code still reads it (tools/dev/rust_shell.py), and what the
//! module asks of C: the raise's first instruction and the handlers' RVAs (undock_screen/c_shared.h,
//! c_kept_plan.h), the raise hook that reads its return address and the vtable swap over function tables
//! (undock_screen/c_kept.h, c_kept_swap.h), the slots' near page, the neighbours' scope and presentation state.
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::*;
use x4::guard;
use x4::patch::CodePage;
use x4::{Address, CText, data};

use super::state::STATE;
use super::types::*;
use super::{
    hooks_install, hooks_restore, lua_export, pins_verify, plans_filter, raises_filter, status_write,
};

/// C's udscr_fn: X4's raise (events, &name), or the tests' stand-in.
pub type Raise = Option<extern "C" fn(*mut c_void, *mut c_void) -> u64>;
/// C's udscr_plan_fn: a game-plan handler (controller).
pub type PlanHandler = Option<extern "C" fn(*mut c_void)>;
/// C's udscr_scope_test: the tests' slot whose scope is open.
pub type ScopeSlot = Option<extern "C" fn() -> c_uint>;

/// The code of an access violation (Windows' EXCEPTION_ACCESS_VIOLATION): C's call through NULL.
const EXCEPTION_ACCESS_VIOLATION: u32 = 0xc000_0005;
/// The violation's kind of an instruction fetch.
const EXECUTE_FAULT: usize = 8;

/// C's call through a NULL function pointer: the access violation it raises.
fn raise_null_call() -> ! {
    guard::raise_with(EXCEPTION_ACCESS_VIOLATION, 0, &[EXECUTE_FAULT, 0]);
    unreachable!("a call through NULL")
}

/// X4's raise (or the stand-in) of `events` and `name`.
pub fn call_raise(original: Raise, events: Address, name: Address) -> u64 {
    let original = original.unwrap_or_else(|| raise_null_call());
    original(events.as_c().cast(), name.as_c().cast())
}

/// A game-plan handler (X4's or the tests') for `controller`.
pub fn call_plan(handler: PlanHandler, controller: Address) {
    let handler = handler.unwrap_or_else(|| raise_null_call());
    handler(controller.as_c().cast());
}

/// X4's handler at `at` (C's cast of X4B(base, rva)).
pub fn plan_handler_at(at: Address) -> PlanHandler {
    at.as_c_fn::<extern "C" fn(*mut c_void)>()
}

/// The raise's first instruction (the C table udscr_head).
pub fn head() -> [u8; HEAD] {
    let mut bytes = [0u8; HEAD];
    memory_copy(bytes.as_mut_ptr(), head_bytes(), HEAD);
    bytes
}

/// C's memcpy of `out.len()` bytes at `at`.
pub fn read_bytes(at: Address, out: &mut [u8]) {
    memory_copy(out.as_mut_ptr(), at.as_c(), out.len());
}

/// The slots' near page, None before it is found.
pub fn page() -> Option<CodePage<PAGE>> {
    CodePage::from_c(slots_page().as_c())
}

/// The status row as gate.undock_screen_status hands it on (srow_done): the bytes and their count.
pub fn status_done() -> ([u8; ROW], usize) {
    let mut out = [0u8; ROW];
    let n = row_length(out.as_mut_ptr().cast(), ROW, status_write::status);
    let done = row_done(CText::of(c"undock_screen_status"), out.as_mut_ptr().cast(), ROW, n);
    (out, if done > 0 { done as usize } else { 0 })
}

x4::c_api! {
    module "presentation/ui/undock_screen" prefix x4udscr;
    state {
        udscr_installed: c_int = STATE.installed;
        udscr_why: CText = STATE.why;
        udscr_shown: [Volatile<i64>; 4] = STATE.shown;
        udscr_held: [Volatile<i64>; 4] = STATE.held;
        udscr_original_test: Option<extern "C" fn(*mut c_void, *mut c_void) -> u64> = STATE.original_test;
        udscr_scope_test: Option<extern "C" fn() -> c_uint> = STATE.scope_test;
        udscr_plan_installed: c_int = STATE.plan_installed;
        udscr_plan_shown: Volatile<i64> = STATE.plan_shown;
        udscr_plan_held: Volatile<i64> = STATE.plan_held;
        udscr_plan_original: [Option<extern "C" fn(*mut c_void)>; 3] = STATE.plan_original;
    }
    functions {
        fn udscr_site(from: usize, base: usize) -> c_uint = raises_filter::site(from, Address::new(base));
        fn udscr_raise_impl(original: Option<extern "C" fn(*mut c_void, *mut c_void) -> u64>, from: usize, events: *mut c_void, name: *mut c_void) -> u64 = raises_filter::raise(original, from, Address::new(events as usize), Address::new(name as usize));
        fn udscr_plan_sits(controller: *mut c_void) = plans_filter::plan_call(0, Address::new(controller as usize));
        fn udscr_plan_foot(controller: *mut c_void) = plans_filter::plan_call(1, Address::new(controller as usize));
        fn udscr_plan_stands(controller: *mut c_void) = plans_filter::plan_call(2, Address::new(controller as usize));
        fn udscr_pins(base: *const u8) -> c_int = flag(pins_verify::pins(Address::new(base as usize)));
        fn udscr_arm() -> c_int = flag(hooks_install::arm());
        fn udscr_restore() = hooks_restore::restore();
        fn udscr_status(out: *mut c_char, capacity: usize) -> c_int = row_length(out, capacity, status_write::status);
    }
    lua {
        lua_undock_screen = lua_export::undock_screen;
        lua_undock_screen_status = lua_export::undock_screen_status;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn image_base() -> Address = "pnat_base";
        fn own_slot() -> c_uint = "(unsigned)stats.slot";
        fn stock_scope_slot() -> c_uint = "(unsigned)pstk_scope_slot";
        fn presenting() -> c_int = "(int)(pres_active && pres_slot == stats.slot && pres_walk_hud && pres_plan_state == 1)";
        fn slots_page() -> Address = "pslot_page";
        fn set_slots_page(page: Address) = "(void)(pslot_page = page)";
        fn slots_alloc_page() -> Address = "pslot_alloc_page()";
        fn raise_hook() -> Address = "(unsigned char *)(void *)udscr_raise";
        fn head_bytes() -> *const u8 = "udscr_head";
        fn plan_rva(which: c_uint) -> c_uint = "udscr_plan_rva[which]";
        fn swap_plans_in() -> c_int = "udscr_plan_swap((void **)(X4B(pnat_base, UDSCR_PLAN_VTABLE)), udscr_plan_original, udscr_plan_ours, 1)";
        fn swap_plans_back() -> c_int = "udscr_plan_swap((void **)(X4B(pnat_base, UDSCR_PLAN_VTABLE)), udscr_plan_ours, udscr_plan_original, 1)";
        fn getup_pin_holds(base: Address) -> c_int = "hash_ok(X4B(base, UDSCR_GETUP_PIN), UDSCR_GETUP_PIN_SIZE, UDSCR_GETUP_PIN_SHA)";
        fn getup_rel_target(rel: i32) -> c_uint = "X4REL(UDSCR_GETUP_RET, rel)";
        fn plan_pins_hold(base: Address) -> c_int = "(hash_ok(X4B(base, PRES_PLAN_COCKPIT), PRES_PLAN_SIZE, PRES_PLAN_COCKPIT_SHA) && hash_ok(X4B(base, PRES_PLAN_FIRSTPERSON), PRES_PLAN_SIZE, PRES_PLAN_FIRSTPERSON_SHA) && hash_ok(X4B(base, UDSCR_PLAN_STAND), UDSCR_PLAN_STAND_SIZE, UDSCR_PLAN_STAND_SHA))";
        fn raise_pin_holds(base: Address) -> c_int = "hash_ok(X4B(base, UDSCR_RAISE), UDSCR_RAISE_SIZE, UDSCR_RAISE_SHA)";
        fn undock_pins_hold(base: Address) -> c_int = "(hash_ok(X4B(base, UDSCR_UNDOCK_PIN), UDSCR_UNDOCK_PIN_SIZE, UDSCR_UNDOCK_PIN_SHA) && hash_ok(X4B(base, UDSCR_UNDOCKED_PIN), UDSCR_UNDOCKED_PIN_SIZE, UDSCR_UNDOCKED_PIN_SHA))";
        fn row_done(name: CText, out: *mut c_char, capacity: usize, n: c_int) -> c_int = "srow_done(name, out, capacity, n)";
        fn memory_copy(to: *mut u8, from: *const u8, size: usize) = "(void)memcpy(to, from, size)";
    }
    constants {
        UDSCR_OTHER = SITE_OTHER;
        UDSCR_UNDOCK = SITE_UNDOCK;
        UDSCR_UNDOCKED = SITE_UNDOCKED;
        UDSCR_GETUP = SITE_GETUP;
        UDSCR_SITES = SITES;
        UDSCR_STUB = STUB;
        UDSCR_TRAMPOLINE = TRAMPOLINE;
        PVIEW_PAGE = PAGE;
        UDSCR_RAISE = data::ui::proposed::function::LUA_EVENT_SINK_RAISE.rva;
        UDSCR_UNDOCK_RET = data::ship::proposed::UNDOCK_PLAYER_SHIP_RETURN_RAISE;
        UDSCR_UNDOCKED_RET = data::ship::proposed::UNDOCK_END_RETURN_RAISE;
        UDSCR_GETUP_RET = data::player::proposed::STAND_UP_RETURN_RAISE;
        UDSCR_UNDOCK_NAME = data::ship::global::STRING_PLAYER_UNDOCK.rva;
        UDSCR_UNDOCKED_NAME = data::ship::global::STRING_PLAYER_UNDOCKED.rva;
        UDSCR_GETUP_NAME = data::player::global::STRING_PLAYER_GET_UP.rva;
    }
    c_includes {
        "presentation/ui/undock_screen/c_kept.h";
        "presentation/ui/undock_screen/c_kept_plan.h";
        "presentation/ui/undock_screen/c_kept_swap.h";
    }
}

/// The raise's 9.00 RVA (UDSCR_RAISE).
pub fn raise_rva() -> u32 {
    data::ui::proposed::function::LUA_EVENT_SINK_RAISE.rva
}

/// The undock's return address after its raise call (UDSCR_UNDOCK_RET).
pub fn undock_return() -> u32 {
    data::ship::proposed::UNDOCK_PLAYER_SHIP_RETURN_RAISE
}

/// The undock end's return address after its raise call (UDSCR_UNDOCKED_RET).
pub fn undocked_return() -> u32 {
    data::ship::proposed::UNDOCK_END_RETURN_RAISE
}

/// The stand-up's return address after its raise call (UDSCR_GETUP_RET).
pub fn getup_return() -> u32 {
    data::player::proposed::STAND_UP_RETURN_RAISE
}

/// 'playerUndock' in X4's image (UDSCR_UNDOCK_NAME).
pub fn undock_name() -> u32 {
    data::ship::global::STRING_PLAYER_UNDOCK.rva
}

/// 'playerUndocked' in X4's image (UDSCR_UNDOCKED_NAME).
pub fn undocked_name() -> u32 {
    data::ship::global::STRING_PLAYER_UNDOCKED.rva
}

/// 'playerGetUp' in X4's image (UDSCR_GETUP_NAME).
pub fn getup_name() -> u32 {
    data::player::global::STRING_PLAYER_GET_UP.rva
}
