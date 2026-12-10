//! CUEI: the cue ordinals of the join save. The save numbers what it writes in its script value table; the table's
//! cue entries map a saved ordinal to the session's runtime ID of that cue. The saver reads the table at its clear
//! (the int3 at the clear's entry, kept C) and carries the pairs sorted by ordinal; the joiner looks a loaded cue's
//! ordinal up.
use x4::data::{cue, script_value_table};
use x4::{Address, crt, image};

use super::c_api::{TablesOut, event_next, reader, rx_cuei_count, rx_cuei_ordinal, rx_cuei_runtime};
use super::state::STATE;
use super::types::CueiRecord;

/// Our bound on the table's nodes (more: the table is not read).
const TABLE_MAX: u64 = 16_000_000;

/// The table's header: a test's stand-in, else X4's table.
fn table_header() -> Address {
    let test = STATE.cuei_table_test.get();
    if !test.is_null() { test } else { image::address(script_value_table::global::INSTANCE.rva) }
}

/// C's join_capture_cuei: every cue entry of the table into t's CUEI records (sorted by ordinal, one per ordinal);
/// seen and other entries counted. False only when the records cannot grow (an unreadable table is no error).
pub fn capture(t: TablesOut) -> bool {
    let header = table_header();
    let read = reader();
    let mut cap: u32 = 0;
    STATE.cuei_seen.set(0);
    STATE.cuei_other.set(0);
    let size = read.read::<u64>(header.offset(script_value_table::proposed::SIZE.offset)).unwrap_or(0);
    if size == 0 || size > TABLE_MAX {
        return true;
    }
    let Some(mut node) = read.read::<Address>(header.offset(script_value_table::proposed::LEFTMOST.offset))
    else {
        return true;
    };
    let mut i: u64 = 0;
    while i < size && !node.is_null() && node != header {
        STATE.cuei_seen.bump();
        match cue_entry(node) {
            Some(record) => {
                if !push(t, &mut cap, record) {
                    return false;
                }
            }
            None => STATE.cuei_other.bump(),
        }
        i += 1;
        node = event_next(node);
    }
    if t.cuei_count() > 1 {
        t.cuei_with(|records| {
            crt::sort(records, |a: &CueiRecord, b: &CueiRecord| order(a.ordinal, b.ordinal));
        });
        let kept = t.cuei_with(distinct_keep);
        t.cuei_count_set(kept);
    }
    true
}

/// C's join_cuei_cmp: -1, 0 or 1 by ordinal.
fn order(x: u32, y: u32) -> i32 {
    if x < y { -1 } else { i32::from(x > y) }
}

/// The sorted records with one per ordinal (the first of each run kept, in place): how many.
fn distinct_keep(records: &mut [CueiRecord]) -> u32 {
    let mut out: usize = 1;
    for i in 1..records.len() {
        if records[i].ordinal != records[out - 1].ordinal {
            records[out] = records[i];
            out += 1;
        }
    }
    out as u32
}

/// A node's cue entry: of the cue type, a value pointer, its ordinal, the pointer a live MD cue's (its vtable) and
/// the cue's runtime ID; None for any other entry or a read that fails (C's chain, in its order).
fn cue_entry(node: Address) -> Option<CueiRecord> {
    let read = reader();
    let kind = read.read::<u32>(node.offset(script_value_table::proposed::NODE_TYPE))?;
    if kind != script_value_table::proposed::TYPE_CUE {
        return None;
    }
    let value = read.read::<usize>(node.offset(script_value_table::proposed::NODE_POINTER)).unwrap_or(0);
    if value == 0 {
        return None;
    }
    let ordinal = read.read::<u32>(node.offset(script_value_table::proposed::NODE_ORDINAL))?;
    let at = Address::new(value.wrapping_sub(cue::SCRIPT_REF_BASE));
    let vtable = read.read::<usize>(at)?;
    if vtable != image::address(cue::global::VTABLE.rva).value() {
        return None;
    }
    let runtime = read.read::<u64>(at.offset(cue::ID)).unwrap_or(0);
    if runtime == 0 {
        return None;
    }
    Some(CueiRecord { runtime, ordinal, reserved: 0 })
}

/// C's JOIN_PUSH on t's CUEI records with the capture's own `cap` (state.h's join_grow): false when it cannot grow.
fn push(t: TablesOut, cap: &mut u32, record: CueiRecord) -> bool {
    if !t.cuei_grow(cap) {
        return false;
    }
    let count = t.cuei_count();
    t.cuei_put(count, record);
    t.cuei_count_set(count + 1);
    true
}

/// C's join_cuei_runtime: the session's runtime ID of the loaded cue the save numbered `ordinal` (a binary search
/// of the package's sorted records); 0 unknown.
pub fn runtime_of(ordinal: u32) -> u64 {
    let count = rx_cuei_count();
    let mut lo: u32 = 0;
    let mut hi = count;
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if rx_cuei_ordinal(mid) < ordinal {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if lo < count && rx_cuei_ordinal(lo) == ordinal { rx_cuei_runtime(lo) } else { 0 }
}
