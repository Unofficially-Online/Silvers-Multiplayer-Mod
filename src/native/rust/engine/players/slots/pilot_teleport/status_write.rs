//! The teleport part of the pilot status row (pilot_stock's status appends it), written as C's snprintf calls
//! wrote it.
use x4::{Ordering, Row};

use super::c_api::{self, PLAYER_SLOTS};
use super::state::STATE;

/// " teleport=<stage>/<installed>/<counts>/<digest> teleport_why= teleport_slot= x4= board=", then " undock=" and
/// " tp<slot>=" for every slot in the mask while the text fits (ptele_status).
pub fn status(row: &mut Row) {
    let counts = &STATE.counts;
    let count = |counter: &x4::AtomicI64| counter.load(Ordering::SeqCst);
    row.append_text(" teleport=").append_ctext(STATE.stage.get()).append_text("/");
    row.append_int(STATE.installed.get())
        .append_text("/")
        .append_i64(count(&counts.applied))
        .append_text("/");
    row.append_i64(count(&counts.held)).append_text("/").append_i64(count(&counts.refused)).append_text("/");
    row.append_i64(count(&counts.passed)).append_text("/").append_hex64(STATE.digest.get());
    row.append_text(" teleport_why=").append_ctext(STATE.why.get());
    row.append_text(" teleport_slot=").append_uint(STATE.failed_slot.get());
    row.append_text(" x4=").append_i64(count(&counts.cameras_back)).append_text("/");
    row.append_i64(count(&counts.taken_off)).append_text("/").append_i64(count(&counts.kept));
    row.append_text(" board=").append_i64(count(&counts.board_noted)).append_text("/");
    row.append_i64(count(&counts.board_done)).append_text("/").append_i64(count(&counts.board_gone));
    if !row.is_empty() && row.fits() {
        row.append_text(" undock=").append_i64(count(&counts.keys)).append_text("/");
        row.append_i64(count(&counts.keys_moved)).append_text("/").append_i64(count(&counts.keys_none));
        row.append_text("/").append_i64(count(&counts.keys_refused)).append_text("/");
        row.append_i64(count(&counts.keys_busy));
    }
    for slot in 2..=PLAYER_SLOTS as u32 {
        if row.is_empty() || !row.fits() {
            break;
        }
        if (c_api::slot_mask() >> (slot - 1)) & 1 == 0 {
            continue;
        }
        let teleport = &STATE.slots[slot as usize];
        row.append_text(" tp").append_uint(slot).append_text("=").append_i64(count(&teleport.applied));
        row.append_text("/")
            .append_i64(count(&teleport.held))
            .append_text("/")
            .append_hex_u64(teleport.room.get());
    }
}
