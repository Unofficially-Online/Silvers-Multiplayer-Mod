//! The continuation of the RENDER_SHOTS row.
use x4::Row;

use super::state::STATE;
use super::{c_api, session_arm};

/// Write the ahead measurements in the order and precision used by the shared Lua binding.
pub fn status(row: &mut Row) {
    row.word("ahead:");
    row.int("armed", c_api::armed());
    row.int("on", c_api::on());
    row.fixed("ramp", c_api::ramp(), 2);
    row.fixed("h", session_arm::horizon(), 1);
    row.u64("huds", STATE.huds.get());
    row.key("ships");
    row.append_uint(c_api::count());
    row.append_text("/");
    row.append_uint(STATE.count_max.get());
    row.u64("steps", STATE.steps.get());
    row.u64("drawn", STATE.drawn.get());
    row.u64("snaps", c_api::snaps());
    row.u64("full", STATE.full.get());
    row.u64("carried", c_api::carried());
    row.fixed("lead_max", STATE.lead_max.get(), 0);
    row.fixed("jump_max", STATE.jump_max.get(), 1);
    row.key("us");
    let average =
        if STATE.steps.get() != 0 { STATE.us_sum.get() as f64 / STATE.steps.get() as f64 } else { 0.0 };
    row.append_fixed(average, 1);
    row.append_text("/");
    row.append_u64(STATE.us_max.get());
    row.u64("died", STATE.died.get());
    row.key("kinds");
    for kind in &STATE.kinds {
        if kind.count.get() == 0 || !row.fits() {
            break;
        }
        row.append_hex(kind.vt.get());
        row.append_text(":");
        row.append_uint(kind.count.get());
        row.append_text(":");
        row.append_fixed(kind.away.get(), 0);
        row.append_text(",");
    }
}
