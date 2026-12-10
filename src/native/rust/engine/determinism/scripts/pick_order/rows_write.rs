//! The rows of the window (PICK_ORDER_ROW: a pick of two or more entries) and the PICK_ORDER status row.
use core::sync::atomic::Ordering;

use x4::data::selection_table;
use x4::{Address, OwnCells, Row, gate};

use super::c_api::target_rva;
use super::state::STATE;
use super::types::{PHASE_ADMITTED, RING, RowCells, TARGETS};

/// The mode names of the status row, by mode.
const MODES: [&str; 3] = ["off", "observe", "canonical"];

/// The ring, when this tick is in the row window.
pub fn ring_in_window() -> Option<OwnCells<RowCells, RING>> {
    let ring = STATE.ring.get()?;
    let in_window = STATE.window_to.get() != 0
        && gate::active()
        && gate::boot_phase() == PHASE_ADMITTED
        && gate::tick() >= STATE.window_from.get()
        && gate::tick() <= STATE.window_to.get();
    if in_window { Some(ring) } else { None }
}

/// One row (C's po_note): claimed, filled field by field (the table's size read again), published.
#[allow(clippy::too_many_arguments)]
pub fn write_note(
    ring: &OwnCells<RowCells, RING>,
    target: u32,
    caller: u32,
    map: Address,
    mode: i32,
    total: i32,
    draw: u32,
    native: i32,
    canon: i32,
) {
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = &ring.rows()[(index as u64 % RING as u64) as usize];
    row.ready.swap(-1, Ordering::SeqCst);
    row.tick.set(gate::tick());
    row.caller.set(caller);
    row.size.set(map.offset(selection_table::SIZE).load_plain::<u64>() as u32);
    row.total.set(total as u32);
    row.draw.set(draw);
    row.target.set(target);
    row.native.set(native as u32);
    row.canon.set(canon as u32);
    row.mode.set(mode);
    row.moved.set(u8::from(native != canon));
    row.ready.swap(index, Ordering::SeqCst);
}

/// Row `index` of the window (C's po_row after its first checks: the ring exists, `index` is below `count`).
pub fn write_row(row: &mut Row<'_>, ring: &OwnCells<RowCells, RING>, index: u64, count: i64) -> i32 {
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &ring.rows()[(index % RING as u64) as usize];
    if r.ready.load(Ordering::SeqCst) != index as i64 {
        return 0;
    }
    let target = r.target.get();
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex("fn", target_rva(if (target as usize) < TARGETS { target } else { 0 }));
    row.hex("caller", r.caller.get());
    row.uint("size", r.size.get());
    row.int("mode", r.mode.get());
    row.uint("total", r.total.get());
    row.uint("draw", r.draw.get());
    row.int("native", r.native.get() as i32);
    row.int("canon", r.canon.get() as i32);
    row.uint("moved", u32::from(r.moved.get()));
    row.end()
}

/// The PICK_ORDER status row.
pub fn write_status(row: &mut Row<'_>) -> i32 {
    let mode = STATE.mode.get().0;
    row.int("installed", STATE.installed.raw());
    row.text("mode", MODES[if (0..3).contains(&mode) { mode as usize } else { 0 }]);
    row.u64("frame", gate::tick());
    row.u64("picks", STATE.picks.get());
    row.u64("small", STATE.small.get());
    row.u64("moved", STATE.moved.get());
    row.i64("rows", STATE.rows.load(Ordering::SeqCst));
    row.key("window");
    row.append_u64(STATE.window_from.get());
    row.append_text("-");
    row.append_u64(STATE.window_to.get());
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.end()
}
