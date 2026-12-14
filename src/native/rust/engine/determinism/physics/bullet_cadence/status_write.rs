//! The BULLET_CADENCE status row (C's bullet_cadence_status): the mode, the site's two bytes (3375 X4's jne,
//! 33eb our jmp), this frame's counters (zeros once the frame has passed), the totals, the camera.
use core::sync::atomic::Ordering;

use x4::c::c_int;
use x4::{Row, gate};

use super::state::STATE;
use super::types::*;
use super::{camera_write, site_read};

/// Bytes of the camera text (C's char camera[160]).
const CAMERA_BYTES: usize = 160;

/// One counter row as `key=moves/tested/same_frame/later`; zeros when `shown` is false.
fn counts_append(row: &mut Row<'_>, key: &str, counts: &Counts, shown: bool) {
    let value = |cell: &x4::Cell<u64>| if shown { cell.get() } else { 0 };
    row.key(key);
    row.append_u64(value(&counts.moves));
    row.append_text("/");
    row.append_u64(value(&counts.tested));
    row.append_text("/");
    row.append_u64(value(&counts.same_frame));
    row.append_text("/");
    row.append_u64(value(&counts.later));
}

/// The row; its length (C's status_end).
pub fn status_write(row: &mut Row<'_>) -> c_int {
    let mut camera = [0u8; CAMERA_BYTES];
    if camera_write::camera_write(&mut camera) <= 0 {
        camera[..6].copy_from_slice(b"error\0");
    }
    let fresh = STATE.tick.get() == gate::tick();
    let mode = match STATE.mode.get() {
        mode::EVERY => "every",
        mode::OBSERVE => "observe",
        _ => "off",
    };
    row.text("mode", mode);
    row.int("armed", STATE.active.load(Ordering::Relaxed));
    row.int("installed", STATE.installed.raw());
    row.hex_digits("site", u32::from(site_read::site_read()), 4);
    let tick = STATE.tick.get();
    row.u64("frame", if tick == u64::MAX { 0 } else { tick });
    counts_append(row, "fixture", &STATE.frame[0], fresh);
    counts_append(row, "other", &STATE.frame[1], fresh);
    counts_append(row, "total_fixture", &STATE.total[0], true);
    counts_append(row, "total_other", &STATE.total[1], true);
    row.u64("first_later", STATE.first_later.get());
    row.u64("unreadable", STATE.unreadable.get());
    row.chars("camera", &camera);
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
    row.end()
}
