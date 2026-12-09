//! The UI_GUARD_STATUS row (counts, and the refused entries by name, most refused first) and the
//! UI_GUARD_REFUSED rows ("tick:name:group:verdict:args,..." since the last call).
use x4::Row;

use super::c_api;
use super::hooks_count::count_installed;
use super::state::{STATE, count};
use super::types::{GROUP_NAMES, MAX, RING};

/// The rows waiting in the ring, as many as fit whole, into `out` (uiguard_refusals_text): its length. The verdict
/// is refused or ui_only (an allowed UI-only call); args is '-' or the call's screen/control or signal.
pub fn write_refusals(out: &mut [u8]) -> i32 {
    out[0] = 0;
    let mut row = Row::begin(out);
    while STATE.ring_tail.get() != STATE.ring_head.get() {
        let tail = STATE.ring_tail.get();
        let refusal = STATE.ring.at((tail % RING) as usize);
        let entry = refusal.index;
        let mark = row.mark();
        if !row.is_empty() {
            row.append_text(",");
        }
        row.append_u64(refusal.tick).append_text(":");
        row.append_ctext(c_api::entry_name(entry)).append_text(":");
        row.append_text(GROUP_NAMES[c_api::entry_group(entry) as usize]).append_text(":");
        row.append_text(if refusal.ui_only != 0 { "ui_only" } else { "refused" }).append_text(":");
        let args_length = refusal.args.iter().position(|&c| c == 0).unwrap_or(refusal.args.len());
        if args_length != 0 {
            row.append_chars(&refusal.args[..args_length]);
        } else {
            row.append_text("-");
        }
        // one snprintf per row in C: a row that does not fit stays in the ring
        if !row.keep_whole(mark, 0) {
            break;
        }
        STATE.ring_tail.set(tail.wrapping_add(1));
    }
    row.len() as i32
}

/// The status row (uiguard_status): 0 when the counts do not fit.
pub fn write_status(row: &mut Row) -> i32 {
    row.ctext("ui_guard", STATE.stage.get());
    row.ctext("why", STATE.why_text.get());
    row.hex("groups", STATE.groups.get());
    row.uint("entries", c_api::guard_count());
    row.uint("installed", count_installed());
    row.i64("passed", count(&STATE.counts.passed));
    row.i64("queries", count(&STATE.counts.queries));
    row.i64("allowed", count(&STATE.counts.allowed));
    row.i64("refused", count(&STATE.counts.refused));
    row.i64("lost", count(&STATE.counts.ring_lost));
    row.key("by");
    if !row.fits() {
        return 0;
    }
    let mut listed = [false; MAX];
    let mut any = false;
    loop {
        let mut best = MAX;
        let mut most = 0i64;
        #[allow(clippy::needless_range_loop)] // C walks the entries by index
        for i in 0..c_api::guard_count() as usize {
            if !listed[i] && count(&STATE.counts.refused_by[i]) > most {
                most = count(&STATE.counts.refused_by[i]);
                best = i;
            }
        }
        if best == MAX {
            break;
        }
        listed[best] = true;
        // an entry whole or the list ends
        let entry = row.mark();
        if any {
            row.append_text(",");
        }
        row.append_ctext(c_api::entry_name(best as u32));
        row.append_text(":");
        row.append_i64(most);
        if !row.keep_whole(entry, 0) {
            break;
        }
        any = true;
    }
    if !any && row.has_room(1) {
        row.append_text("-");
    }
    row.length()
}
