//! What the C unit sees of scan mode while C code still reads it (tools/dev/rust_shell.py): the state under its C
//! names, the functions pilot_slots, pilot_native and the tests call, X4's three scan functions through C's table
//! scm_fn, and the neighbours: pilot_stock (the mode's flags, ships and counters), ui_replay (the slot's player,
//! the activity, the scan start), pilot_native (the player, the stock mode), pilot_stock_view (the CAS),
//! event_order (the thread block), the gate's step time.
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{flag, row, row_length};
use x4::data::{component, player, player_controller};
use x4::facts::Slot;
use x4::{Address, CText};

use super::state::STATE;
use super::types::{GRACE_SECONDS, RATE};
use super::{
    diagnosis_write, hook_install, hook_restore, hud_apply, lua_export, mode_apply, mode_read, pins_verify,
    scan_apply, status_write,
};

/// X4's can-scan test (player, target, 0) (C: scm_fns.can).
pub type CanFn = extern "C" fn(*mut c_void, *mut c_void, u8) -> u8;
/// X4's scan abort (player) (C: scm_fns.abort).
pub type AbortFn = extern "C" fn(*mut c_void);
/// X4's scan finish (player, target, level) (C: scm_fns.finish).
pub type FinishFn = extern "C" fn(*mut c_void, *mut c_void, c_int);
/// A vtable test taking an int: the player's control test, IsClass (byte answer).
type TestFn = extern "C" fn(*mut c_void, c_int) -> u8;

/// The player slots (pilot_slots' PILOT_SLOTS).
pub const PLAYER_SLOTS: u32 = 8;
/// The target's in-the-world byte (C: SCM_ALIVE).
pub const IN_UNIVERSE_OFFSET: usize = component::IN_UNIVERSE.offset;

/// C's scm_fns: X4's can-scan, abort and finish (the deep scan's arming fills them; C tests fill fakes).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Functions {
    /// Can this scan start (player, target, 0).
    pub can: Option<CanFn>,
    /// The scan's abort.
    pub abort: Option<AbortFn>,
    /// The scan's finish at a level.
    pub finish: Option<FinishFn>,
}

impl Functions {
    /// No functions (before arming).
    pub const NONE: Self = Self { can: None, abort: None, finish: None };

    /// The running image's functions (C: scm_scan_arm's X4P casts).
    pub fn from_image() -> Self {
        Self {
            can: Some(player::proposed::function::CAN_START_SCAN.as_c_fn()),
            abort: Some(player::proposed::function::ABORT_SCAN.as_c_fn()),
            finish: Some(player::proposed::function::FINISH_SCAN.as_c_fn()),
        }
    }
}

/// X4's can-scan of `target` for `player_object` (scm_fn.can, called unchecked as C).
pub fn can(player_object: Address, target: Address) -> bool {
    let can = STATE.functions.get().can.expect("scm_fn.can");
    can(player_object.as_c().cast(), target.as_c().cast(), 0) != 0
}

/// X4's scan abort for `player_object` (scm_fn.abort).
pub fn abort(player_object: Address) {
    let abort = STATE.functions.get().abort.expect("scm_fn.abort");
    abort(player_object.as_c().cast());
}

/// X4's scan finish of `target` at `level` (scm_fn.finish).
pub fn finish(player_object: Address, target: Address, level: c_int) {
    let finish = STATE.functions.get().finish.expect("scm_fn.finish");
    finish(player_object.as_c().cast(), target.as_c().cast(), level);
}

/// `object`'s vtable entry at `slot` called with `argument`, both loads plain as C's (a NULL entry raises the
/// access violation C's call through NULL raises, for the caller's guard).
pub fn call_test(object: Address, slot: Slot, argument: c_int) -> u8 {
    let vtable = object.load_plain::<usize>();
    let entry = Address::new(vtable).offset(slot.offset()).load_plain::<usize>();
    match Address::new(entry).as_c_fn::<TestFn>() {
        Some(test) => test(object.as_c().cast(), argument),
        None => {
            x4::guard::raise_with(EXCEPTION_ACCESS_VIOLATION, 0, &[EXECUTE_FAULT, 0]);
            0
        }
    }
}

/// The access violation a call through NULL raises (Windows' code).
const EXCEPTION_ACCESS_VIOLATION: u32 = 0xc000_0005;
/// The access violation's kind: an execute fault.
const EXECUTE_FAULT: usize = 8;

/// C's `accept_ui()`.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// pilot_stock's scm_armed.
pub fn armed() -> bool {
    armed_c() != 0
}

/// pilot_stock's scm_armed = value.
pub fn set_armed(value: c_int) {
    set_armed_c(value);
}

/// pilot_stock's scm_scan_on.
pub fn scan_on() -> bool {
    scan_on_c() != 0
}

/// pilot_stock's scm_scan_on = value.
pub fn set_scan_on(value: c_int) {
    set_scan_on_c(value);
}

/// The ship (runtime ID) slot k's mode was started in (scm_ship[k]).
pub fn ship(k: u32) -> u64 {
    ship_c(k)
}

/// scm_ship[k] = runtime.
pub fn set_ship(k: u32, runtime: u64) {
    set_ship_c(k, runtime);
}

/// Every slot's ship cleared (memset of scm_ship).
pub fn ships_clear() {
    ships_clear_c();
}

/// The mode's four counters to zero.
pub fn counters_clear() {
    counters_clear_c();
}

/// One more mode left (++scm_left).
pub fn left_bump() {
    left_bump_c();
}

/// Modes started (scm_starts).
pub fn starts() -> u64 {
    starts_c()
}

/// Modes stopped (scm_stops).
pub fn stops() -> u64 {
    stops_c()
}

/// Modes left with the ship (scm_left).
pub fn left() -> u64 {
    left_c()
}

/// Mode keys refused (scm_unavailable).
pub fn unavailable() -> u64 {
    unavailable_c()
}

/// Slot k's player as the UI replay names it (uirep_slot_player).
pub fn slot_player(k: u32) -> Address {
    slot_player_c(k)
}

/// Slot k's player record (pslots[k].player).
pub fn slot_record_player(k: u32) -> Address {
    slot_record_player_c(k)
}

/// Slot k's ship's runtime ID (pslots[k].runtime).
pub fn slot_runtime(k: u32) -> u64 {
    slot_runtime_c(k)
}

/// Slot k walks (pslots[k].walking).
pub fn slot_walking(k: u32) -> bool {
    slot_walking_c(k) != 0
}

/// Slot k's activity set to none (uirep_set_activity(&pslots[k], 0)).
pub fn slot_activity_off(k: u32) {
    slot_activity_off_c(k);
}

/// The session's slot count (pilot_slot_count).
pub fn slot_count() -> u32 {
    slot_count_c()
}

/// This client's own slot (stats.slot).
pub fn own_slot() -> u32 {
    own_slot_c()
}

/// The step's game time (gate_step_dt: SETA scales it).
pub fn step_dt() -> f64 {
    step_dt_c()
}

/// The universe's player (pnat_player()).
pub fn native_player() -> Address {
    native_player_c()
}

/// The component with this runtime ID (uirep_component).
pub fn component_of(id: u64) -> Address {
    component_of_c(id)
}

/// The UI's scan-start wrapper with the universe's player and `target` (uirep_call_scan_start).
pub fn call_scan_start(target: Address) -> bool {
    call_scan_start_c(target) != 0
}

/// This thread's X4 thread block (event_order_tls()).
pub fn event_order_tls() -> Address {
    event_order_tls_c()
}

/// The stock slots and the UI replay with its travel family are armed.
pub fn stock_and_travel() -> bool {
    stock_and_travel_c() != 0
}

/// The UI replay's flight family is armed.
pub fn flight_family() -> bool {
    flight_family_c() != 0
}

/// The key's case is the pinned one.
pub fn key_case_pinned() -> bool {
    key_case_pinned_c() != 0
}

/// The deep scan's block, can-scan, abort and finish are the pinned ones (C's order).
pub fn scan_functions_pinned() -> bool {
    scan_functions_pinned_c() != 0
}

/// The abort tests' je becomes a jmp by the CAS.
pub fn tests_site_patch() -> bool {
    tests_site_patch_c() != 0
}

/// The progress body's je becomes a jmp by the CAS.
pub fn body_site_patch() -> bool {
    body_site_patch_c() != 0
}

/// X4's je back at the abort tests by the CAS.
pub fn tests_site_restore() -> bool {
    tests_site_restore_c() != 0
}

/// X4's je back at the progress body by the CAS.
pub fn body_site_restore() -> bool {
    body_site_restore_c() != 0
}

x4::c_api! {
    module "presentation/ui/scan_mode" prefix x4scm;
    state {
        scm_fn: Functions = STATE.functions;
        scm_pins_checked: c_int = STATE.pins_checked;
        scm_scan_pins_checked: c_int = STATE.scan_pins_checked;
        scm_patched: c_int = STATE.patched;
        scm_scan_ticks: u64 = STATE.scan_ticks;
        scm_scan_finished: u64 = STATE.scan_finished;
        scm_scan_aborted: u64 = STATE.scan_aborted;
        scm_scan_lost: u64 = STATE.scan_lost;
        scm_why: CText = STATE.why;
        scm_scan_why: CText = STATE.scan_why;
    }
    functions {
        fn scm_pins() -> c_int = flag(pins_verify::pins());
        fn scm_scan_pins() -> c_int = flag(pins_verify::scan_pins());
        fn scm_mode_on(slot: c_uint) -> c_int = flag(mode_read::mode_on(slot));
        fn scm_scan_step(player: Address, now: f64) -> c_int = scan_apply::scan_step(player, now);
        fn scm_level_result(prior: c_int, own: c_int) -> c_int = hud_apply::result(prior, own);
        fn scm_hud_edges(k: c_uint, player: Address, ship: Address, now: f64) = hud_apply::edges(k, player, ship, now);
        fn scm_frame_slot(k: c_uint, now: f64) -> c_int = mode_apply::frame_slot(k, now);
        fn scm_scan_script() -> c_int = flag(scan_apply::scan_script());
        fn scm_scan_diag(out: *mut c_char, capacity: usize) -> c_int = row_length(out, capacity, diagnosis_write::diagnosis);
        fn scm_arm() -> c_int = flag(hook_install::arm());
        fn scm_stop() = hook_restore::stop();
        fn scm_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_scan_mode = lua_export::scan_mode;
        lua_scan_mode_status = lua_export::scan_mode_status;
        lua_scan_start = lua_export::scan_start;
        lua_scan_diag = lua_export::scan_diag;
    }
    imports {
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn armed_c() -> c_int = "scm_armed";
        fn set_armed_c(value: c_int) = "(void)(scm_armed = value)";
        fn scan_on_c() -> c_int = "scm_scan_on";
        fn set_scan_on_c(value: c_int) = "(void)(scm_scan_on = value)";
        fn ship_c(k: c_uint) -> u64 = "scm_ship[k]";
        fn set_ship_c(k: c_uint, runtime: u64) = "(void)(scm_ship[k] = runtime)";
        fn ships_clear_c() = "(void)memset(scm_ship, 0, sizeof(scm_ship))";
        fn counters_clear_c() = "(void)(scm_starts = scm_stops = scm_unavailable = scm_left = 0)";
        fn left_bump_c() = "(void)(++scm_left)";
        fn starts_c() -> u64 = "scm_starts";
        fn stops_c() -> u64 = "scm_stops";
        fn left_c() -> u64 = "scm_left";
        fn unavailable_c() -> u64 = "scm_unavailable";
        fn slot_player_c(k: c_uint) -> Address = "(unsigned char *)(uintptr_t)uirep_slot_player(k)";
        fn slot_record_player_c(k: c_uint) -> Address = "pslots[k].player";
        fn level_reset_c() = "(void)(scm_levels.asks = scm_levels.raised = 0)";
        fn level_install_c() -> c_int = "scm_level_install()";
        fn level_restore_c() = "scm_level_restore()";
        fn level_installed_c() -> c_int = "scm_levels.installed";
        fn level_ask_c() = "(void)InterlockedIncrement64(&scm_levels.asks)";
        fn level_raise_c() = "(void)InterlockedIncrement64(&scm_levels.raised)";
        fn level_asks_c() -> i64 = "scm_levels.asks";
        fn level_raised_c() -> i64 = "scm_levels.raised";
        fn hud_ship_c(k: c_uint) -> Address = "(unsigned char *)pslots[k].ship";
        fn hud_slot_c() -> c_uint = "pstk_capture_slot";
        fn hud_wanted_c() -> c_int = "scm_hud.wanted";
        fn hud_want_c(wanted: c_int) = "(void)(scm_hud.wanted = wanted)";
        fn hud_on_c() -> c_int = "scm_hud.on";
        fn hud_enable_c() = "(void)(scm_hud.on = 1)";
        fn hud_reset_c() = "scm_hud_reset()";
        fn hud_install_c() -> c_int = "scm_hud_install()";
        fn hud_uninstall_c() = "(void)scm_hud_uninstall()";
        fn hud_installed_c() -> c_int = "scm_hud.installed";
        fn hud_why_c() -> CText = "scm_hud.why";
        fn hud_reason_c(reason: CText) = "(void)(scm_hud.why = reason)";
        fn hud_finish_c(player: Address) = "(void)(scm_hud.finished_player = player)";
        fn hud_finished_c(player: Address) -> c_int = "player && scm_hud.finished_player == player";
        fn hud_target_c() -> Address = "scm_hud.target";
        fn hud_set_target_c(target: Address) = "(void)(scm_hud.target = target)";
        fn hud_deliver_c(kind: c_uint, ship: Address, target: Address, now: f64) = "scm_hud_deliver(kind, ship, target, now)";
        fn hud_kept_c() -> i64 = "scm_hud.kept";
        fn hud_delivered_c(kind: c_uint) -> i64 = "scm_hud.delivered[kind]";
        fn hud_presented_c() -> i64 = "scm_hud.presented";
        fn hud_faults_c() -> i64 = "scm_hud.faults";
        fn slot_runtime_c(k: c_uint) -> u64 = "pslots[k].runtime";
        fn slot_walking_c(k: c_uint) -> c_int = "pslots[k].walking";
        fn slot_activity_off_c(k: c_uint) = "uirep_set_activity(&pslots[k], 0)";
        fn slot_count_c() -> c_uint = "pilot_slot_count";
        fn own_slot_c() -> c_uint = "stats.slot";
        fn step_dt_c() -> f64 = "gate_step_dt()";
        fn native_player_c() -> Address = "(unsigned char *)(uintptr_t)pnat_player()";
        fn component_of_c(id: u64) -> Address = "(unsigned char *)(uintptr_t)uirep_component(id)";
        fn call_scan_start_c(target: Address) -> c_int = "uirep_call_scan_start((uint64_t)(uintptr_t)pnat_player(), (uint64_t)(uintptr_t)target, 0, 0, 0, 0, 0, 0) != 0";
        fn event_order_tls_c() -> Address = "(unsigned char *)event_order_tls()";
        fn stock_and_travel_c() -> c_int = "pnat_armed && pnat_mode == PNAT_MODE_STOCK && uirep_armed && (uirep_families & UIREP_FAMILY_TRAVEL)";
        fn flight_family_c() -> c_int = "(uirep_families & UIREP_FAMILY_FLIGHT) != 0";
        fn key_case_pinned_c() -> c_int = "hash_ok(X4P(SCM_KEY_CASE), SCM_KEY_CASE_SIZE, SCM_KEY_CASE_SHA)";
        fn scan_functions_pinned_c() -> c_int = "hash_ok(X4P(SCM_BLOCK), SCM_BLOCK_SIZE, SCM_BLOCK_SHA) && hash_ok(X4P(SCM_CAN), SCM_CAN_SIZE, SCM_CAN_SHA) && hash_ok(X4P(SCM_ABORT), SCM_ABORT_SIZE, SCM_ABORT_SHA) && hash_ok(X4P(SCM_FINISH), SCM_FINISH_SIZE, SCM_FINISH_SHA)";
        fn tests_site_patch_c() -> c_int = "pview_cas(SCM_SKIP_TESTS, scm_tests_was, scm_tests_off, sizeof(scm_tests_off))";
        fn body_site_patch_c() -> c_int = "pview_cas(SCM_SKIP_BODY, scm_body_was, scm_body_off, sizeof(scm_body_off))";
        fn tests_site_restore_c() -> c_int = "pview_cas(SCM_SKIP_TESTS, scm_tests_off, scm_tests_was, sizeof(scm_tests_was))";
        fn body_site_restore_c() -> c_int = "pview_cas(SCM_SKIP_BODY, scm_body_off, scm_body_was, sizeof(scm_body_was))";
    }
    constants {
        SCM_ACTIVITY = player::ACTIVITY;
        SCM_SCAN = player::proposed::ACTIVITY_SCAN;
        SCM_KEY_CASE = player_controller::proposed::ACTION_HANDLER_SCAN_MODE_CASE_SITE;
        SCM_TARGET = player::SCAN_TARGET;
        SCM_PROGRESS = player::SCAN_PROGRESS;
        SCM_LEVEL = player::SCAN_LEVEL;
        SCM_GRACE = player::SCAN_GRACE_UNTIL;
        SCM_ALIVE = IN_UNIVERSE_OFFSET;
        SCM_BLOCK = player::proposed::UPDATE_SCAN_BLOCK_SITE;
        SCM_SKIP_TESTS = player::proposed::site::UPDATE_SCAN_ABORT_TESTS_SITE.rva;
        SCM_SKIP_BODY = player::proposed::site::UPDATE_SCAN_BODY_SITE.rva;
        SCM_CAN = player::proposed::function::CAN_START_SCAN.rva;
        SCM_ABORT = player::proposed::function::ABORT_SCAN.rva;
        SCM_FINISH = player::proposed::function::FINISH_SCAN.rva;
        SCM_GRACE_SECONDS = GRACE_SECONDS;
        SCM_RATE = RATE;
        PILOT_SLOTS = PLAYER_SLOTS;
        PRES_TARGET = player::proposed::SOFT_TARGET;
    }
    layouts {
        type scm_fns = Functions { can: can, abort: abort, finish: finish };
    }
}
