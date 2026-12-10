//! What the C unit sees of the UI replay while C code still reads it (tools/dev/rust_shell.py), and what the
//! replay's Rust parts ask of C: the arming and the families (players/input), the slots' presence, the call hooks'
//! table and specs (hooks.h, sites.h), X4's portable IDs (uirep_fn), the other families' rules and status parts, and
//! the counters of the parts that stay C. The parts not in Rust stay C (presentation/ui/replay/ui_replay/*.h,
//! included through presentation/ui/replay/ui_replay_parts.h after the switch).
use x4::c::*;
use x4::{CText, Row};

use super::state::STATE;
use super::types::*;
use super::{
    events_push, refs_encode, refusals_note, sections_stage, sections_take, sections_verify, status_write,
};

/// Where a refusal's reason goes (C's `const char **why`); the other families write it themselves.
#[derive(Clone, Copy)]
pub struct Why(Word<usize>);

impl Why {
    /// The reason pointer C handed over; C writes through it without a check.
    fn from_c(why: *mut *const c_char) -> Self {
        Self(Word::from_c(why.cast::<usize>()).expect("why"))
    }

    /// C's `*why = text`.
    pub fn set(self, text: CText) {
        self.0.set(text.as_ptr() as usize);
    }

    /// The pointer, for another family's rule.
    fn as_c(self) -> *mut *const c_char {
        self.0.as_ptr().cast()
    }
}

/// Whether this slot's player is present at `tick` (pilot_slot_present(stats.slot, tick)).
pub fn own_slot_present(tick: u64) -> bool {
    is(own_slot_present_c(tick))
}

/// Whether slot `slot`'s player is present at `tick` (pilot_slot_present).
pub fn slot_present(slot: u32, tick: u64) -> bool {
    is(slot_present_c(slot, tick))
}

/// Whether the UI replay is armed (uirep_armed).
pub fn armed() -> bool {
    is(armed_c())
}

/// Whether this client records its own slot's input (pstk_capturing).
pub fn capturing() -> bool {
    is(capturing_c())
}

/// Whether missions per player are armed (mpp_armed): slots 2+ apply the events family in their own scope.
pub fn mpp_armed() -> bool {
    is(mpp_armed_c())
}

/// Whether players/input/pilot_early stages at the step's start (pilot_early).
pub fn pilot_early() -> bool {
    is(pilot_early_c())
}

/// Whether one of the client-local scopes is open: the UI's move, a presentation dispatch, the presentation scope, a
/// render slot (C reads them in that order).
pub fn ui_scope_open() -> bool {
    is(ui_scope_open_c())
}

/// Whether the reload hold is armed (players/ui_reload_hold's uirh_armed).
pub fn reload_hold_armed() -> bool {
    is(reload_hold_armed_c())
}

/// Whether call hook `hook` has a call spec (uirep_spec_of(hook) != NULL).
pub fn spec_known(hook: u32) -> bool {
    is(spec_known_c(hook))
}

/// The bytes a queue event of `data` takes, 0 when not valid (uirep_queue_length).
pub fn queue_length(data: &[u8]) -> u32 {
    queue_length_c(data.as_ptr(), data.len() as c_uint)
}

/// The bytes a generic call event of hook `hook` takes in `data` (uirep_call_length of its spec).
pub fn call_length(hook: u32, data: &[u8]) -> u32 {
    call_length_c(hook, data.as_ptr(), data.len() as c_uint)
}

/// Whether a travel activity event is valid for `slot` (uirep_activity_valid, travel.h).
pub fn activity_valid(slot: u32, activity: i32, stop: bool) -> bool {
    is(activity_valid_c(slot, activity, flag(stop)))
}

/// presentation/ui/menus/ui_compslot's rule for its op (uics_event_ok).
pub fn compslot_event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    is(compslot_ok_c(slot, code, data.as_ptr(), data.len() as c_uint, why.as_c()))
}

/// presentation/ui/menus/ui_trade's rule for its two ops (uitrade_event_ok).
pub fn trade_event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    is(trade_ok_c(slot, code, data.as_ptr(), data.len() as c_uint, why.as_c()))
}

/// presentation/ui/menus/ui_build's rule for its parts (uibuild_event_ok).
pub fn build_event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    is(build_ok_c(slot, code, data.as_ptr(), data.len() as c_uint, why.as_c()))
}

/// players/factions/ui_faction's rule for its parts (uifac_event_ok).
pub fn faction_event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    is(faction_ok_c(slot, code, data.as_ptr(), data.len() as c_uint, why.as_c()))
}

/// players/missions/ui_missions' rule for the mission and conversation ops (uimis_event_ok).
pub fn missions_event_ok(slot: u32, code: u32, data: &[u8], why: Why) -> bool {
    is(missions_ok_c(slot, code, data.as_ptr(), data.len() as c_uint, why.as_c()))
}

/// The component slots' status part at a row's end (uics_status).
pub fn compslot_status(part: &mut [u8]) -> c_int {
    compslot_status_c(part.as_mut_ptr().cast(), part.len())
}

/// The reload hold's status part at a row's end (uirh_status).
pub fn reload_hold_status(part: &mut [u8]) -> c_int {
    reload_hold_status_c(part.as_mut_ptr().cast(), part.len())
}

/// The last activity starts' and stops' callers as text (uirep_act_text, travel.h); snprintf's count.
pub fn act_text(out: &mut [u8]) -> c_int {
    act_text_c(out.as_mut_ptr().cast(), out.len())
}

/// A reference's 12 bytes at a C pointer.
fn reference_mut<'a>(at: *mut u8) -> &'a mut [u8; REF] {
    <&mut [u8; REF]>::try_from(slice_mut(at, REF)).expect("reference")
}

/// A reference's 12 bytes at a C pointer, read only.
fn reference<'a>(at: *const u8) -> &'a [u8; REF] {
    <&[u8; REF]>::try_from(slice(at, REF)).expect("reference")
}

/// C's uirep_section_ok: 1 and `*capture16`, or 0 and `*why`.
fn section_ok_c(
    slot: c_uint,
    bytes: *const u8,
    n: c_uint,
    capture16: *mut u16,
    why: *mut *const c_char,
) -> c_int {
    match sections_verify::section_ok(slot, slice(bytes, n as usize), Why::from_c(why)) {
        Some(tick) => {
            Word::from_c(capture16).expect("capture16").set(tick);
            1
        }
        None => 0,
    }
}

/// C's uirep_get_ref: the runtime ID, and the check into `*check`.
fn get_ref_c(bytes: *const u8, check: *mut u32) -> u64 {
    let (runtime, portable_check) = refs_encode::get_ref(reference(bytes));
    Word::from_c(check).expect("check").set(portable_check);
    runtime
}

x4::c_api! {
    module "presentation/ui/replay/ui_replay" prefix x4uirep;
    state {
        uirep_stage_name: CText = STATE.stage_name;
        uirep_why: CText = STATE.why;
        uirep_installed: c_int = STATE.installed;
        uirep_restored: c_int = STATE.restored;
        uirep_pins_checked: c_int = STATE.pins_checked;
        uirep_replaying: Volatile<c_long> = STATE.replaying;
        uirep_stopped: c_int = STATE.stopped;
        uirep_queue: [Event; 64] = STATE.queue;
        uirep_queue_head: c_uint = STATE.queue_head;
        uirep_queue_count: c_uint = STATE.queue_count;
        uirep_ring: [[Staged; 64]; 8] = STATE.ring;
        uirep_refusals: [Refusal; 32] = STATE.refusals;
        uirep_refusal_head: c_uint = STATE.refusal_head;
        uirep_refusal_tail: c_uint = STATE.refusal_tail;
        uirep_frame_tick: u64 = STATE.frame_tick;
        uirep_frame_hash: u64 = STATE.frame_hash;
        uirep_results_hash: u64 = STATE.results_hash;
        uirep_results_tick: u64 = STATE.results_tick;
        uirep_frame_events: c_uint = STATE.frame_events;
        uirep_captured: Volatile<i64> = STATE.captured;
        uirep_refused: Volatile<i64> = STATE.refused;
        uirep_taken: Volatile<i64> = STATE.taken;
        uirep_staged_count: Volatile<i64> = STATE.staged_count;
        uirep_applied_native: Volatile<i64> = STATE.applied_native;
        uirep_applied_lua: Volatile<i64> = STATE.applied_lua;
        uirep_stale: Volatile<i64> = STATE.stale;
        uirep_passed: Volatile<i64> = STATE.passed;
        uirep_scope_start: Volatile<i64> = STATE.scope_start;
        uirep_scope_stop: Volatile<i64> = STATE.scope_stop;
        uirep_scope_refused: Volatile<i64> = STATE.scope_refused;
        uirep_scope_nested: Volatile<i64> = STATE.scope_nested;
        uirep_unavailable: Volatile<i64> = STATE.unavailable;
        uirep_guard_refused: Volatile<i64> = STATE.guard_refused;
        uirep_target_passed: Volatile<i64> = STATE.target_passed;
        uirep_lua_errors: Volatile<i64> = STATE.lua_errors;
        uirep_waits: Volatile<i64> = STATE.waits;
        uirep_calls_applied: Volatile<i64> = STATE.calls_applied;
        uirep_travel_left: Volatile<i64> = STATE.travel_left;
        uirep_ap_placed: Volatile<i64> = STATE.ap_placed;
        uirep_ap_rotated: Volatile<i64> = STATE.ap_rotated;
        uirep_ap_unnamed: Volatile<i64> = STATE.ap_unnamed;
        uirep_ap_last: [c_char; 168] = STATE.ap_last;
    }
    functions {
        fn uirep_local_phase() -> c_int = flag(events_push::local_phase());
        fn uirep_capture_now() -> c_int = flag(events_push::capture_now());
        fn uirep_note_refusal_detail(what: *const c_char, why: *const c_char, detail: *const c_char) =
            refusals_note::note_detail(CText::from_c(what), CText::from_c(why), cstr(detail));
        fn uirep_note_refusal(what: *const c_char, why: *const c_char) =
            refusals_note::note(CText::from_c(what), CText::from_c(why));
        fn uirep_guard_refuse(slot: c_uint) = refusals_note::guard_refuse(slot);
        fn uirep_op_name(op: c_uint) -> *const c_char = refusals_note::op_name(op).as_ptr();
        fn uirep_push(op: c_uint, data: *const u8, length: c_uint) -> c_int =
            flag(events_push::push(op, slice(data, length.min(EVENT_FIT as c_uint + 1) as usize)));
        fn uirep_check_of(runtime: u64) -> u32 = refs_encode::check_of(runtime);
        fn uirep_put_ref(out: *mut u8, runtime: u64) = refs_encode::put_ref(reference_mut(out), runtime);
        fn uirep_get_ref(bytes: *const u8, check: *mut u32) -> u64 = get_ref_c(bytes, check);
        fn uirep_event_ok(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            flag(sections_verify::event_ok(slot, op, slice(data, n as usize), Why::from_c(why)));
        fn uirep_section_ok(slot: c_uint, b: *const u8, n: c_uint, capture16: *mut u16, why: *mut *const c_char) -> c_int =
            section_ok_c(slot, b, n, capture16, why);
        fn uirep_take(tick: u64, budget: c_uint, out: *mut u8) -> c_uint =
            sections_take::take(tick, slice_mut(out, budget.min(SECTION_MAX as c_uint) as usize));
        fn uirep_stage(slot: c_uint, bytes: *const u8, length: c_uint, now: u64, why: *mut *const c_char) -> c_int =
            flag(sections_stage::stage(slot, slice(bytes, length as usize), now, Why::from_c(why)));
        fn uirep_refusals_text(out: *mut c_char, capacity: usize) -> c_int =
            status_write::refusals_text(slice_mut(out.cast::<u8>(), capacity));
        fn uirep_status(out: *mut c_char, capacity: usize) -> c_int =
            row(out, capacity, |row: &mut Row<'_>| status_write::status(row));
    }
    imports {
        fn stats_issued() -> u64 = "(uint64_t)stats.issued";
        fn own_slot_present_c(tick: u64) -> c_int = "pilot_slot_present(stats.slot, tick)";
        fn slot_present_c(slot: c_uint, tick: u64) -> c_int = "pilot_slot_present(slot, tick)";
        fn ui_thread() -> c_ulong = "ui_thread";
        fn ui_scope_open_c() -> c_int =
            "(uirep_ui_depth > 0 || uirep_dispatch_depth > 0 || pres_open || render_rng_in_slot)";
        fn hit_apply_depth() -> c_long = "InterlockedCompareExchange(&hitn_apply_depth, 0, 0)";
        fn hit_apply_stock_bump() = "(void)++hitn_apply_stock";
        fn hook_name(slot: c_uint) -> CText = "uirep_hooks[slot].name";
        fn hook_family(hook: c_uint) -> c_uint = "uirep_hooks[hook].family";
        fn spec_known_c(hook: c_uint) -> c_int = "uirep_spec_of(hook) != NULL";
        fn call_length_c(hook: c_uint, data: *const u8, n: c_uint) -> c_uint =
            "uirep_call_length(uirep_spec_of(hook), data, n)";
        fn queue_length_c(data: *const u8, n: c_uint) -> c_uint = "uirep_queue_length(data, n)";
        fn activity_valid_c(slot: c_uint, activity: c_int, stop: c_int) -> c_int =
            "uirep_activity_valid(slot, activity, stop)";
        fn build_before_push(op: c_uint) = "uibuild_before_push(op)";
        fn armed_c() -> c_int = "uirep_armed";
        fn families() -> c_uint = "uirep_families";
        fn capturing_c() -> c_int = "pstk_capturing";
        fn capture_start() -> u64 = "pstk_capture_start";
        fn pilot_stop() -> u64 = "pilot_stop";
        fn pilot_delay() -> c_uint = "pilot_delay";
        fn pilot_early_c() -> c_int = "pilot_early";
        fn slot_mask() -> c_uint = "pstk_slot_mask";
        fn mpp_armed_c() -> c_int = "mpp_armed";
        fn portable_of(runtime: u64) -> u64 = "uirep_fn.portable ? uirep_fn.portable(runtime) : 0";
        fn compslot_ok_c(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            "uics_event_ok(slot, op, data, n, why)";
        fn trade_ok_c(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            "uitrade_event_ok(slot, op, data, n, why)";
        fn build_ok_c(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            "uibuild_event_ok(slot, op, data, n, why)";
        fn faction_ok_c(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            "uifac_event_ok(slot, op, data, n, why)";
        fn missions_ok_c(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            "uimis_event_ok(slot, op, data, n, why)";
        fn cine_calls(kind: c_uint) -> i64 = "uirep_cine_calls[kind]";
        fn cine_repeats() -> i64 = "uirep_cine_repeats";
        fn other_ship_refused() -> i64 = "uirep_other_ship_refused";
        fn other_ship_skipped() -> i64 = "uirep_other_ship_skipped";
        fn q_captured() -> i64 = "uirep_q_captured";
        fn q_calls() -> i64 = "uirep_q_calls";
        fn q_skipped() -> i64 = "uirep_q_skipped";
        fn q_creates() -> i64 = "uirep_q_creates";
        fn q_mapped() -> i64 = "uirep_q_mapped";
        fn q_moved() -> i64 = "uirep_q_moved";
        fn target_ui() -> i64 = "uirep_target_ui";
        fn target_ui_refused() -> i64 = "uirep_target_ui_refused";
        fn target_md() -> i64 = "uirep_target_md";
        fn route_faults() -> i64 = "uirep_route_faults";
        fn route_last(i: c_uint) -> u32 = "uirep_route_last[i]";
        fn route_last_count() -> c_uint = "uirep_route_last_count";
        fn reload_hold_armed_c() -> c_int = "uirh_armed";
        fn compslot_status_c(out: *mut c_char, capacity: usize) -> c_int = "uics_status(out, capacity)";
        fn reload_hold_status_c(out: *mut c_char, capacity: usize) -> c_int = "uirh_status(out, capacity)";
        fn act_text_c(out: *mut c_char, capacity: usize) -> c_int = "uirep_act_text(out, capacity)";
    }
    constants {
        UIREP_VERSION = VERSION;
        UIREP_HEAD = HEAD;
        UIREP_SECTION_MAX = SECTION_MAX;
        UIREP_EVENT_MAX = EVENT_MAX;
        UIREP_EVENT_FIT = EVENT_FIT;
        UIREP_EVENTS_MAX = EVENTS_MAX;
        UIREP_QUEUE = QUEUE;
        UIREP_RING = RING;
        UIREP_REF = REF;
        UIREP_OFFSET = OFFSET;
        UIREP_REFUSALS = REFUSALS;
        UIREP_DETAIL = DETAIL;
        UIREP_HOOKS = HOOKS;
        UIREP_LUA_GLOBALS = LUA_GLOBALS;
        UIREP_ROUTE_SHOWN = ROUTE_SHOWN;
        UIREP_ACT_ROWS = ACT_ROWS;
        UIREP_ACT_FRAMES = ACT_FRAMES;
        PILOT_SLOTS = PILOT_SLOTS;
        UIREP_OP_ACTIVITY_START = op::ACTIVITY_START;
        UIREP_OP_ACTIVITY_STOP = op::ACTIVITY_STOP;
        UIREP_OP_TARGET_SET = op::TARGET_SET;
        UIREP_OP_TARGET_CLEAR = op::TARGET_CLEAR;
        UIREP_OP_CALL = op::CALL;
        UIREP_OP_ORDERS_CLEAR = op::ORDERS_CLEAR;
        UIREP_OP_ORDERS_CLEAR2 = op::ORDERS_CLEAR2;
        UIREP_OP_LUA_CALL = op::LUA_CALL;
        UIREP_OP_QUEUE = op::QUEUE;
        UIREP_OP_QUEUE_PARAM = op::QUEUE_PARAM;
        UIREP_OP_QUEUE_LIST = op::QUEUE_LIST;
        UIREP_OP_LUA_GLOBAL = op::LUA_GLOBAL;
        UIREP_OP_MISSION = op::MISSION;
        UIREP_OP_CONVERSATION = op::CONVERSATION;
        UICS_OP = op::COMPSLOT;
        UITRADE_OP_LUA = op::TRADE_LUA;
        UITRADE_OP_FFI = op::TRADE_FFI;
        UIINV_OP_CLICK = op::INVENTORY_CLICK;
        UIINV_KINDS = INVENTORY_KINDS;
        UIBUILD_OP_PART = op::BUILD_PART;
        UIFAC_OP_PART = op::FACTION_PART;
        UIREP_FAMILY_TRAVEL = family::TRAVEL;
        UIREP_FAMILY_TARGET = family::TARGET;
        UIREP_FAMILY_ORDERS = family::ORDERS;
        UIREP_FAMILY_QUEUE = family::QUEUE;
        UIREP_FAMILY_EVENTS = family::EVENTS;
        UIREP_FAMILY_INVENTORY = family::INVENTORY;
    }
    layouts {
        type uirep_event = Event { op: op, length: length, data: data };
        type uirep_staged = Staged { tick: tick, present: present, length: length, bytes: bytes };
        type uirep_refusal = Refusal { tick: tick, what: what, why: why, detail: detail };
    }
}
