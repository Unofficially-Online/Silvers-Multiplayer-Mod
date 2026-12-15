//! The refusal rows for the probe's log, and the ops' names they carry (C's ui_replay/capture.h).
use x4::{CText, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::{DETAIL, REFUSALS, op};

/// Note a refusal of `what` for `why` with a detail text (C's uirep_note_refusal_detail): counted always, a row only
/// while the ring has room.
pub fn note_detail(what: CText, why: CText, detail: Option<&[u8]>) {
    STATE.refused.fetch_add(1, Ordering::SeqCst);
    let head = STATE.refusal_head.get();
    if head.wrapping_sub(STATE.refusal_tail.get()) as usize >= REFUSALS {
        return;
    }
    let at = head as usize % REFUSALS;
    let mut row = STATE.refusals.at(at);
    row.tick = c_api::stats_issued();
    row.what = what;
    row.why = why;
    // snprintf(detail, 120, "%s", ...): the text cut to 119 bytes and ended; the bytes behind it stay.
    let text = detail.unwrap_or(&[]);
    let kept = text.len().min(DETAIL - 1);
    row.detail[..kept].copy_from_slice(&text[..kept]);
    row.detail[kept] = 0;
    STATE.refusals.set_at(at, row);
    STATE.refusal_head.set(head.wrapping_add(1));
}

/// Note a refusal without a detail (C's uirep_note_refusal).
pub fn note(what: CText, why: CText) {
    note_detail(what, why, None);
}

/// A guard refusal of the call hook `slot`: not replayed yet (C's uirep_guard_refuse).
pub fn guard_refuse(slot: u32) {
    STATE.guard_refused.fetch_add(1, Ordering::SeqCst);
    note(c_api::hook_name(slot), CText::of(c"not_replayed_yet"));
}

/// An op's name in the refusal rows (C's uirep_op_name); "?" for an op of no family.
pub fn op_name(code: u32) -> CText {
    CText::of(match code {
        op::ACTIVITY_START => c"activity_start",
        op::ACTIVITY_STOP => c"activity_stop",
        op::TARGET_SET => c"target_set",
        op::TARGET_CLEAR => c"target_clear",
        op::CALL => c"call",
        op::ORDERS_CLEAR => c"orders_clear",
        op::ORDERS_CLEAR2 => c"orders_clear2",
        op::LUA_CALL => c"lua_call",
        op::QUEUE => c"queue",
        op::QUEUE_PARAM => c"queue_param",
        op::QUEUE_LIST => c"queue_list_param",
        op::LUA_GLOBAL => c"lua_global",
        op::MISSION => c"mission",
        op::CONVERSATION => c"conversation",
        op::PLAN_EVENT => c"plan_event",
        op::COMPSLOT => c"compslot",
        op::TRADE_LUA => c"trade_lua",
        op::TRADE_FFI => c"trade_ffi",
        op::INVENTORY_CLICK => c"inventory_click",
        op::FACTION_PART => c"faction_part",
        op::BULK_PART => c"bulk_part",
        _ => c"?",
    })
}
