//! The refusal log: every refusal counted, a press logged and a range only at its edge from rest to deflection,
//! in a ring the dispatchers write (X4's input update) and gate.pilot_native_refusals drains (UI thread).
use x4::Row;

use super::c_api::*;
use super::ids_filter::name;
use super::types::{KIND_RANGE, KIND_STATE, REFUSAL_RING};

/// The kinds' names in the log, by kind.
const KIND_NAMES: [&str; 3] = ["action", "state", "range"];

/// pnat_refuse(kind, id, value): counted; a state's release is not logged, a range only when it leaves rest.
pub fn refuse(kind: u32, id: i32, value: i32) {
    count_refused();
    if kind == KIND_STATE && value == 0 {
        return; // releases are counted, presses logged
    }
    if kind == KIND_RANGE {
        let slot = id as u32 & 63;
        let deflected = u8::from(value != 0);
        if range_active(slot) == deflected {
            return;
        }
        set_range_active(slot, deflected);
        if deflected == 0 {
            return;
        }
    }
    if refusal_head().wrapping_sub(refusal_tail()) >= REFUSAL_RING {
        count_refusal_dropped();
        return;
    }
    write_refusal(refusal_head() % REFUSAL_RING, issued(), kind, id as u32, value);
    advance_refusal_head();
}

/// pnat_refusals_text(out, capacity): the log drained as "tick:kind:0xid:NAME:value" items, comma separated, as
/// far as whole items fit; the length (an item that does not fit stays in the log).
pub fn text(out: &mut [u8]) -> i32 {
    let capacity = out.len();
    let mut n = 0usize;
    out[0] = 0;
    while refusal_tail() != refusal_head() {
        let i = refusal_tail() % REFUSAL_RING;
        let (tick, kind, id, value) = (refusal_tick(i), refusal_kind(i), refusal_id(i), refusal_value(i));
        let mut row = Row::begin(&mut out[n..]);
        row.append_text(if n != 0 { "," } else { "" })
            .append_u64(tick)
            .append_char(b':')
            .append_text(KIND_NAMES[kind as usize])
            .append_text(":0x")
            .append_hex(id)
            .append_char(b':')
            .append_ctext(name(kind, id))
            .append_char(b':')
            .append_int(value);
        let more = row.length();
        if more < 0 || n + more as usize >= capacity {
            break;
        }
        n += more as usize;
        advance_refusal_tail();
    }
    n as i32
}

/// pnat_async_fail(why): a handler or a window found its precondition broken: the first why kept, the next pass
/// stops; counted for this module and for the pilot.
pub fn async_fail(why: x4::CText) {
    if fail_stage().is_null() {
        set_fail_stage(why);
    }
    set_failed();
    count_async_failure();
    count_pilot_failure();
}
