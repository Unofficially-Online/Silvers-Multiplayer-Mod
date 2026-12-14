//! The saver's BODY list after the walk: sorted by (portable ID, which), a duplicate refused (C's join_body_sort).
use core::cmp::Ordering;
use core::ffi::c_int;

use x4::crt;

use super::c_api::{Tables, note_duplicate};
use super::state::STATE;
use super::types::BodyRecord;

/// Sorts the tables' records (UCRT's qsort, as C) and refuses an equal neighbour with the join's note
/// "body_duplicate,id=<hex>" (0); 1 with the count kept as the capture's.
pub fn verify_records(tables: Tables) -> c_int {
    let records = tables.bodies_mut();
    if !records.is_empty() {
        crt::sort(records, compare_records);
    }
    for i in 1..records.len() {
        if compare_records(&records[i], &records[i - 1]) == 0 {
            return note_duplicate(records[i].portable);
        }
    }
    STATE.cap.set(records.len() as u32);
    1
}

/// C's join_body_cmp: by portable ID, then by which; -1, 0 or 1.
fn compare_records(x: &BodyRecord, y: &BodyRecord) -> i32 {
    match x.portable.cmp(&y.portable).then(x.which.cmp(&y.which)) {
        Ordering::Less => -1,
        Ordering::Equal => 0,
        Ordering::Greater => 1,
    }
}
