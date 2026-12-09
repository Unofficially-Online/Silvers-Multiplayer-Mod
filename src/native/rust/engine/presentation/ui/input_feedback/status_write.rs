//! The feedback= part of the SPEECH_LOCAL row: installed/own/held/passed/voiced/drew, intact, why.
use core::sync::atomic::Ordering;

use x4::Row;

use super::hook_restore::intact;
use super::state::STATE;

/// feedback=installed/own/held/passed/voiced/drew intact= why= (C: ifb_status, continuing the row).
pub fn status(row: &mut Row) {
    row.key("feedback");
    row.append_int(STATE.installed.get());
    for counter in [&STATE.own, &STATE.held, &STATE.passed, &STATE.voiced, &STATE.drew] {
        row.append_text("/");
        row.append_i64(counter.load(Ordering::SeqCst));
    }
    row.int("intact", i32::from(intact()));
    row.ctext("why", STATE.why.get());
}
