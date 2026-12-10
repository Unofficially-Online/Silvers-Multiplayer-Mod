//! The joiner's ID map: the package's ID records (a saver's runtime ID, the session's portable key, its class) in
//! an open-addressed table of their own, built at the load (join_load), read by the import observer.
use x4::lockstep::mix;
use x4::{Address, os};

use super::c_api::{
    id_record_bytes, id_runtime, ids_count, map_entry_put, map_mask, map_mask_set, map_runtime, map_set,
    map_table,
};

/// The table's first size as a power of two (C's JOIN_IDMAP_BITS).
pub const MAP_BITS: u32 = 21;

/// Our bound on the table's size (it doubles while under twice the records).
const MAP_SIZE_MAX: u32 = 1 << 26;

/// The first slot of `runtime` in a table of mask `mask` (C's join_idmap_slot).
fn slot_of(runtime: u64, mask: u32) -> u32 {
    (mix(runtime) & u64::from(mask)) as u32
}

/// C's join_idmap_build: the table made (zeroed pages) and every record of the package entered; false when the
/// pages cannot be had, a record has no runtime ID, the table is full or a runtime ID comes twice.
pub fn build() -> bool {
    let count = ids_count();
    let mut size: u32 = 1 << MAP_BITS;
    while size < count.wrapping_mul(2) && size < MAP_SIZE_MAX {
        size <<= 1;
    }
    let table = os::alloc(size as usize * id_record_bytes()).unwrap_or(Address::NULL);
    map_set(table);
    if table.is_null() {
        return false;
    }
    let mask = size - 1;
    map_mask_set(mask);
    for i in 0..count {
        let runtime = id_runtime(i);
        if runtime == 0 {
            return false;
        }
        let mut s = slot_of(runtime, mask);
        let mut probes: u32 = 0;
        loop {
            if probes > mask {
                return false;
            }
            let there = map_runtime(s);
            if there == 0 {
                map_entry_put(s, i);
                break;
            }
            if there == runtime {
                return false;
            }
            s = (s + 1) & mask;
            probes += 1;
        }
    }
    true
}

/// C's join_idmap_find: the slot holding `runtime`'s record; None without a table, for 0, or not entered.
pub fn find(runtime: u64) -> Option<u32> {
    if map_table().is_null() || runtime == 0 {
        return None;
    }
    let mask = map_mask();
    let mut s = slot_of(runtime, mask);
    let mut probes: u32 = 0;
    while probes <= mask {
        let there = map_runtime(s);
        if there == 0 {
            return None;
        }
        if there == runtime {
            return Some(s);
        }
        s = (s + 1) & mask;
        probes += 1;
    }
    None
}
