//! Named faults: what the module could not do, counted per site, the first rows of each site in a ring, so a
//! stop with reason 55 has a row (C's flight_fault, flight_fault_reset, flight_fault_row,
//! flight_fault_status).
use core::ffi::c_int;

use x4::{Ordering, Row, gate};

use super::state::STATE;
use super::types::{FAULT_NAMES, FAULT_RING, FAULT_ROWS_PER_SITE, FAULT_SITES};

/// One fault at `site` for `actor`; `other` is the runtime ID found; a fatal one counts a failure. Any
/// thread.
pub fn fault(site: u32, actor: u32, other: u64, fatal: bool) {
    let seen = STATE.fault_counts[site as usize].fetch_add(1, Ordering::SeqCst) + 1;
    if fatal {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
    }
    if seen > FAULT_ROWS_PER_SITE as i64 {
        return;
    }
    let index = STATE.fault_rows.fetch_add(1, Ordering::SeqCst);
    if index >= FAULT_RING as i64 {
        return;
    }
    let row = &STATE.fault_ring[index as usize];
    row.tick.set(gate::tick());
    row.other.set(other);
    row.site.set(site);
    row.actor.set(actor);
    row.fatal.set(u32::from(fatal));
    row.ready.store(index + 1, Ordering::SeqCst);
}

/// Every count and row cleared (the tests).
pub fn reset() {
    for count in &STATE.fault_counts {
        count.store(0, Ordering::Relaxed);
    }
    for row in &STATE.fault_ring {
        row.ready.store(0, Ordering::Relaxed);
        row.tick.set(0);
        row.other.set(0);
        row.site.set(0);
        row.actor.set(0);
        row.fatal.set(0);
    }
    STATE.fault_rows.store(0, Ordering::Relaxed);
}

/// Row `index` of the ring into `row`; 0 when it is past the ring or not written yet.
pub fn fault_row(index: u64, row: &mut Row<'_>) -> c_int {
    if index >= FAULT_RING as u64 {
        return 0;
    }
    let r = &STATE.fault_ring[index as usize];
    if r.ready.load(Ordering::SeqCst) != index as i64 + 1 {
        return 0;
    }
    let site = r.site.get();
    let name = FAULT_NAMES[if (site as usize) < FAULT_SITES { site as usize } else { 0 }];
    row.u64("index", index)
        .u64("tick", r.tick.get())
        .text("site", name)
        .uint("actor", r.actor.get())
        .hex64("other", r.other.get())
        .uint("fatal", r.fatal.get());
    row.end()
}

/// The status: failures, truncated obstacle lists, rows, and each site's count ("-" for none); 0 when cut.
pub fn status(row: &mut Row<'_>) -> c_int {
    row.u64("failures", STATE.failures.load(Ordering::Relaxed))
        .u64("truncated", STATE.avoidance_truncated.load(Ordering::Relaxed))
        .i64("rows", STATE.fault_rows.load(Ordering::Relaxed))
        .key("sites");
    if !row.fits() {
        return 0;
    }
    let mut any = false;
    for (i, name) in FAULT_NAMES.iter().enumerate() {
        let count = STATE.fault_counts[i].load(Ordering::SeqCst);
        if count == 0 {
            continue;
        }
        if any {
            row.append_text(",");
        }
        row.append_text(name).append_text(":").append_i64(count);
        if !row.fits() {
            return 0;
        }
        any = true;
    }
    if !any {
        if !row.has_room(1) {
            return 0;
        }
        row.append_text("-");
    }
    row.length()
}
