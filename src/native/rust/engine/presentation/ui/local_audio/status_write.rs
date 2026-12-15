//! The LOCAL_AUDIO row: installed, on, the music calls, the space music, the walk's faults, the collect sounds,
//! why arming failed.
use core::sync::atomic::{AtomicI64, Ordering};

use x4::Row;

use super::state::STATE;

/// Counters joined by "/" after the row's last key.
fn append_counters(row: &mut Row, counters: &[&AtomicI64]) {
    for (i, counter) in counters.iter().enumerate() {
        if i != 0 {
            row.append_text("/");
        }
        row.append_i64(counter.load(Ordering::SeqCst));
    }
}

/// installed= on= music= spaces= walk_faults= collect= why= (C: laud_status).
pub fn status(row: &mut Row) {
    row.int("installed", STATE.installed.get());
    row.int("on", STATE.on.get());
    row.key("music");
    append_counters(row, &[&STATE.calls, &STATE.own, &STATE.dropped, &STATE.other]);
    row.key("spaces");
    row.append_i64(STATE.spaces.load(Ordering::SeqCst));
    row.append_text("/");
    row.append_hex_u64(STATE.last.get());
    row.i64("walk_faults", STATE.walk_faults.load(Ordering::SeqCst));
    row.key("collect");
    append_counters(row, &[&STATE.collect_p1, &STATE.collect_dropped, &STATE.collect_own]);
    row.key("alert");
    row.append_int(STATE.alert_on.get());
    row.append_text("/");
    append_counters(
        row,
        &[&STATE.alert_own, &STATE.alert_dropped, &STATE.alert_other, &STATE.alert_runs, &STATE.alert_x4],
    );
    row.ctext("why", STATE.why.get());
}
