//! The WEAPON_FIRE_RNG status row (C's wfire_status): counters, then the frame's keyed shots while the row fits
//! (the weapon's key / the shot index), then how many more; a row that does not fit is nothing.
use core::sync::atomic::Ordering;

use x4::c::c_int;
use x4::{Row, gate};

use super::state::STATE;
use super::types::*;

/// The row; its length, 0 when the counters do not fit (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    row.int("installed", STATE.installed.raw());
    row.u64("frame", gate::tick());
    let fresh = STATE.tick.get() == gate::tick();
    row.u64("keyed", if fresh { STATE.frame_keyed.get() } else { 0 });
    row.u64("total_keyed", STATE.keyed.get());
    row.u64("native", STATE.native.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.u64("table_full", STATE.table_full.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
    if !row.fits() {
        return 0;
    }
    let frame = if STATE.tick.get() == gate::tick() { STATE.frame_keyed.get() } else { 0 };
    let listed = frame.min(FRAME_SHOTS as u64);
    row.text("shots", if listed != 0 { "" } else { "-" });
    let mut i = 0;
    while row.fits() && i < listed {
        if i != 0 {
            row.append_text(",");
        }
        let shot = &STATE.frame_shots[i as usize];
        row.append_hex64(shot.key.get());
        row.append_text("/");
        row.append_u64(shot.shot.get());
        i += 1;
    }
    if row.fits() && frame > listed {
        row.append_text(",+");
        row.append_u64(frame - listed);
    }
    row.end()
}
