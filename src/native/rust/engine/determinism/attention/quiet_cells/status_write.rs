//! The QUIET_CELLS status row (C's qc_status). failures= prints the same counter as bad=: a watch reads failures=.
use core::sync::atomic::Ordering::Relaxed;

use x4::Row;
use x4::c::c_int;

use super::state::STATE;
use super::types::mode;

/// The row; its length (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == mode::SKIP {
            "skip"
        } else if mode == mode::CHECK {
            "check"
        } else {
            "off"
        },
    );
    row.int("fault", STATE.fault.load(Relaxed));
    row.u64("failures", STATE.bad.load(Relaxed) as u64);
    row.u64("asked", STATE.asked.load(Relaxed) as u64);
    row.u64("quiet", STATE.quiet.load(Relaxed) as u64);
    row.u64("skipped", STATE.skipped.load(Relaxed) as u64);
    row.u64("active", STATE.active.load(Relaxed) as u64);
    row.u64("active_same", STATE.active_same.load(Relaxed) as u64);
    row.u64("bad", STATE.bad.load(Relaxed) as u64);
    row.u64("builds", STATE.builds.load(Relaxed) as u64);
    row.u64("field_reads", STATE.field_reads.load(Relaxed) as u64);
    row.key("most");
    row.append_text("regions:");
    row.append_int(STATE.most_regions.load(Relaxed));
    row.append_text(",fields:");
    row.append_int(STATE.most_fields.load(Relaxed));
    row.key("none");
    row.append_text("reader:");
    row.append_u64(STATE.no_reader.load(Relaxed) as u64);
    row.append_text(",room:");
    row.append_u64(STATE.no_room.load(Relaxed) as u64);
    row.append_text(",list:");
    row.append_u64(STATE.no_list.load(Relaxed) as u64);
    row.u64("contended", STATE.contended.load(Relaxed) as u64);
    row.end()
}
