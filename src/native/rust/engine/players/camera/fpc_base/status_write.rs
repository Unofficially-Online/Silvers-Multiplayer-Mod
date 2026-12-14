//! The FPC_BASE row, written as C's status calls wrote it.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_OFF, MODE_ON};

/// "installed=.. on=.. mode=on|observe|off calls=.. p1=.. seated=.. original=.. slots=.. slot_seated=..
/// slot_target=.. kept=.. why=.. ui=<installed>/<kept>/<now>/<max>" (fpcb_status; its caller answers status_end).
pub fn status(row: &mut Row) {
    let mode = STATE.mode.get();
    row.int("installed", STATE.installed.raw());
    row.int("on", i32::from(mode != MODE_OFF));
    row.text(
        "mode",
        if mode == MODE_ON {
            "on"
        } else if mode == MODE_OBSERVE {
            "observe"
        } else {
            "off"
        },
    );
    row.i64("calls", STATE.calls.load(Ordering::Relaxed));
    row.i64("p1", STATE.p1.load(Ordering::Relaxed));
    row.i64("seated", STATE.seated.load(Ordering::Relaxed));
    row.i64("original", STATE.original.load(Ordering::Relaxed));
    row.i64("slots", STATE.slots.load(Ordering::Relaxed));
    row.i64("slot_seated", STATE.slot_seated.load(Ordering::Relaxed));
    row.i64("slot_target", STATE.slot_target.load(Ordering::Relaxed));
    row.i64("kept", STATE.kept.load(Ordering::Relaxed));
    row.ctext("why", STATE.why.get());
    row.key("ui");
    row.append_int(c_api::ui_installed());
    row.append_text("/");
    row.append_i64(c_api::ui_kept());
    row.append_text("/");
    row.append_i64(c_api::ui_now());
    row.append_text("/");
    row.append_i64(c_api::ui_max());
}
