//! The OWN_THROTTLE row: the bank as tick T left it, the held key, and what the HUD's latest call showed against
//! the simulation's answer (hud= its tick), with that tick's calls and the range of the m/s over them.
use x4::Row;

use super::state::STATE;
use super::types::Bank;

/// The row of tick `t` (othr_row; its caller answers status_end).
pub fn row(row: &mut Row, b: &Bank, key: i32, t: u64) {
    row.u64("tick", t);
    row.general("s", f64::from(b.s), 4);
    row.general("desired", f64::from(b.desired), 4);
    row.general("smoothed", f64::from(b.smoothed), 4);
    row.int("key", key);
    let last = STATE.shown.last.get();
    if row.fits() && last.tick != 0 && last.tick.wrapping_add(1) >= t {
        row.u64("hud", last.tick);
        row.general("shown", last.s_shown, 4);
        row.key("targeted");
        row.append_general(last.t_sim, 4).append_text("/").append_general(last.t_shown, 4);
        row.key("boost");
        row.append_int(last.b_sim).append_text("/").append_int(last.b_shown);
        row.key("travel");
        row.append_int(last.tr_sim).append_text("/").append_int(last.tr_shown);
        row.key("actual");
        row.append_general(last.actual_sim, 4).append_text("/").append_general(last.actual_shown, 4);
        row.key("mps");
        row.append_general(last.mps_sim, 6).append_text("/").append_general(last.mps_shown, 6);
        row.general("dv", last.dv, 3);
        row.uint("calls", last.calls);
        row.key("range");
        row.append_general(last.mps_lo, 6).append_text("..").append_general(last.mps_hi, 6);
        row.append_text("/")
            .append_general(last.shown_lo, 6)
            .append_text("..")
            .append_general(last.shown_hi, 6);
        row.key("response");
        row.append_int(last.resp).append_text("/").append_general(last.resp_target, 4);
    } else {
        row.text("hud", "-");
    }
}
