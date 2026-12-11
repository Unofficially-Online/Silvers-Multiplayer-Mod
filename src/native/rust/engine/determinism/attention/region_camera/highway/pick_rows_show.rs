//! The policy pick rows' status rows and arm (C's rc_pick_row, rc_pick_rows_arm); the ring and its counters stay in
//! region_camera_parts.h (C), written by pick_rows_log's notes. The frame thread arms; any thread reads.
use core::ffi::{c_int, c_uint};

use x4::{Row, gate};

use super::super::c_api::{
    PickRow, armed_groups, pick_row_get, pick_rows_count, pick_rows_from, pick_rows_set, pick_rows_ticks,
    policy,
};
use super::super::types::row_group;

/// Rows the policy ring keeps (C's RC_PICK_ROWS).
const PICK_ROWS: u64 = 65536;
/// The longest window of rows an arm takes (ticks).
const MAX_TICKS: c_uint = 600;

/// Pick row `index` as a status row: 0 when not written yet; "evicted" when overwritten.
pub fn pick_row(index: u64, row: &mut Row) -> c_int {
    let count = pick_rows_count();
    if index.cast_signed() >= count {
        return 0;
    }
    let ring = PICK_ROWS.cast_signed();
    if count > ring && index < (count - ring).cast_unsigned() {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let mut r = PickRow::default();
    pick_row_get(index % PICK_ROWS, &mut r);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.hex("site", r.site);
    row.uint("two", u32::from(r.two));
    row.hex64("key", r.key);
    row.hex_u64("runtime", r.runtime);
    row.uint("mover", u32::from(r.mover));
    if r.has_pos != 0 && row.fits() {
        row.key("pos");
        for (i, value) in r.pos.iter().enumerate() {
            if i > 0 {
                row.append_text(",");
            }
            row.append_fixed(f64::from(*value), 3);
        }
    }
    if r.has_ab != 0 && row.fits() {
        row.uint("a", r.a);
        row.uint("b", r.b);
        row.uint("pend", r.pend);
    }
    row.end()
}

/// Arms the pick rows before the first admitted frame with the policy or mining / XS on (ticks 1..`ticks`, or
/// `from`..`from + ticks`, also on a joiner); armed already: whether with these values.
pub fn pick_rows_arm(ticks: c_uint, from: u64) -> bool {
    if pick_rows_ticks() != 0 {
        return gate::active() && pick_rows_ticks() == ticks && pick_rows_from() == from;
    }
    let groups = (1 << row_group::MINING) | (1 << row_group::XS);
    if !(policy() != 0 || armed_groups() & groups != 0)
        || !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || (from == 0 && gate::tick() != 0)
        || !gate::on_frame_thread()
        || ticks == 0
        || ticks > MAX_TICKS
    {
        return false;
    }
    pick_rows_set(ticks, from);
    true
}
