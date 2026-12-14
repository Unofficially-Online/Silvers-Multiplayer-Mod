//! What the C unit sees of the mission waypoint while C code still reads it (tools/dev/rust_shell.py): the
//! state the module's test and the status dump read and write, install / pass / restore / status, the record
//! function X4 calls through the page, and what the module asks of missions per player and the slots.
use x4::c::void as c_void;
use x4::c::{Opaque, Volatile, c_char, c_int, c_uint, flag, row_part};
use x4::hook::Code;
use x4::{Address, CText};

use super::state::STATE;
use super::types::{ENTRY_TARGETS, LAST_SLOT, PERIOD, PHASE, RECORD_BYTES, RECORD_WAYPOINT, SLOTS};
use super::{frame_rule, lua_export, patch_install, slot_pass, status_write};

/// The per-slot tables' length by its C name (an array length).
const AMW_SLOTS: usize = SLOTS;
/// One entry of the mission manager's missions vector (ui_missions' UIMIS_MISSION_SIZE).
const MISSION_ENTRY_BYTES: usize = x4::data::mission_entry::proposed::SIZE as usize;
/// A missions vector longer than this is read as empty (missions per player's MPP_MISSIONS_MAX).
const MISSIONS_MAX: usize = 4096;

/// The record function as the page jumps to it (C's `(void *)amw_record`: the Rust export).
pub fn record_entry() -> Code {
    Code::from_c(record_entry_c().as_c().cast()).expect("amw_record")
}

/// Eight bytes at `at` by the probe's guarded sample read (core/gate.c); false when unreadable.
pub fn sample_u64(at: Address, value: &mut u64) -> bool {
    sample_read_u64(at, value) != 0
}

/// One entry's bytes in the missions vector.
pub fn mission_entry_bytes() -> usize {
    MISSION_ENTRY_BYTES
}

/// The longest missions vector read.
pub fn missions_max() -> usize {
    MISSIONS_MAX
}

/// The caller is the UI thread and the gate accepts calls.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// `expected` at a 9.00 RVA swapped for `value` by view_points' compare-and-swap; whether it was there.
pub fn swap_bytes(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    view_cas_bytes(rva, expected.as_ptr(), value.as_ptr(), expected.len() as c_uint) != 0
}

/// Missions per player is armed.
pub fn missions_armed() -> bool {
    missions_armed_c() != 0
}

/// A simulation script frame on the slots' frame thread, missions per player armed, no presentation scope
/// (C's order).
pub fn frame_open() -> bool {
    frame_open_c() != 0
}

/// Missions per player armed, no slot scope, active-mission, presentation or A1 frame open, the slots'
/// frame thread (C's order).
pub fn pass_open() -> bool {
    missions_armed() && scope_or_frame_open_c() == 0 && frame_thread_c() != 0
}

/// Slot 1's simulation active mission is known (the first frame learnt it).
pub fn a1_known() -> bool {
    a1_known_c() != 0
}

/// Slot `k`'s scope entered; false when refused.
pub fn scope_enter(k: u32) -> bool {
    scope_enter_c(k) != 0
}

x4::c_api! {
    module "players/missions/mission_waypoint" prefix x4amw;
    state {
        amw_installed: c_int = STATE.installed;
        amw_why: CText = STATE.why;
        amw_id: [u64; AMW_SLOTS] = STATE.id;
        amw_mission: [u64; AMW_SLOTS] = STATE.mission;
        amw_known: [c_int; AMW_SLOTS] = STATE.known;
        amw_answered: Volatile<i64> = STATE.counts.answered;
        amw_native: Volatile<i64> = STATE.counts.native;
        amw_none: Volatile<i64> = STATE.counts.none;
        amw_refreshes: Volatile<i64> = STATE.counts.refreshes;
        amw_refused: Volatile<i64> = STATE.counts.refused;
        amw_original_test: Option<extern "C" fn(Opaque) -> Opaque> = STATE.tests.original;
        amw_copy_test: Option<extern "C" fn(Opaque, *const c_void)> = STATE.tests.copy;
        amw_route_test: Option<extern "C" fn(Opaque)> = STATE.tests.route;
        amw_free_test: Option<extern "C" fn(Opaque)> = STATE.tests.free;
        amw_frame_test: c_int = STATE.tests.frame;
    }
    functions {
        #[hook] fn amw_record(manager: Opaque) -> Opaque = frame_rule::record(manager);
        fn amw_install() -> c_int = flag(patch_install::install());
        fn amw_restore() = patch_install::restore();
        fn amw_pins() -> c_int = flag(patch_install::pins());
        fn amw_pass(tick: u64) = slot_pass::pass(tick);
        fn amw_status(out: *mut c_char, cap: usize) -> c_int = row_part(out, cap, status_write::status);
    }
    lua {
        lua_mpp_waypoint = lua_export::mpp_waypoint;
    }
    imports {
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn missions_armed_c() -> c_int = "mpp_armed";
        fn issued() -> u64 = "stats.issued";
        fn frame_open_c() -> c_int = "mpp_armed && script_rng_current && !pres_open && pslot_frame_thread()";
        fn scope_slot() -> c_uint = "pstk_scope_slot";
        fn scope_or_frame_open_c() -> c_int =
            "pstk_scope_slot || mpp_active_open || pres_open || mpp_a1_open";
        fn frame_thread_c() -> c_int = "pslot_frame_thread()";
        fn manager() -> Address = "uimis_manager(UIMIS_MISSION_MANAGER)";
        fn slot_player(k: c_uint) -> Address = "pslots[k].player";
        fn a1_known_c() -> c_int = "mpp_a1_known";
        fn active_mission(k: c_uint) -> u64 = "mpp_active[k]";
        fn scope_enter_c(k: c_uint) -> c_int = "pslot_enter(k)";
        fn scope_leave(k: c_uint) = "(void)pslot_leave(k)";
        fn sample_read_u64(at: Address, value: &mut u64) -> c_int = "sample_read(at, value, 8)";
        fn record_entry_c() -> Address = "(unsigned char *)(void *)amw_record";
        fn view_cas_bytes(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int =
            "view_cas_bytes(rva, expected, value, n)";
    }
    constants {
        AMW_ENTRY_TARGETS = ENTRY_TARGETS;
        AMW_RECORD_WAYPOINT = RECORD_WAYPOINT;
        AMW_RECORD_BYTES = RECORD_BYTES;
        AMW_PERIOD = PERIOD;
        AMW_PHASE = PHASE;
        AMW_SLOTS = AMW_SLOTS;
        PILOT_SLOTS = LAST_SLOT;
        UIMIS_MISSION_SIZE = MISSION_ENTRY_BYTES;
        UIMIS_MISSIONS = x4::data::mission_manager::MISSIONS;
        MPP_MISSIONS_MAX = MISSIONS_MAX;
    }
}
