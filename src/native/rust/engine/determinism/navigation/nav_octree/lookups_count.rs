//! Group identical lookups within a frame, then append each group to the ring at the join.
use x4::{Address, image};

use super::c_api as c;
use super::types::{LOOK_ROWS, Lookup, NOCT_LOOK_FRAME};
use super::x4_needs::LOOK_RETURNS;

/// Match the original return address. Unknown invalidations use the tail jump, other misses use site 9.
pub fn site_of(address: Address, invalidation: bool) -> u32 {
    let rva = image::rva900_of(address);
    let (mut sites, fallback) = if invalidation { (4..8, 8) } else { (0..4, 9) };
    sites.find(|&site| LOOK_RETURNS.at(site as usize) as usize == rva).unwrap_or(fallback)
}

/// Compare full-width arguments before truncating the fields of a newly observed row.
pub fn note(id: u64, site: u32, flag: u32, ask: u32, result: u32) {
    let count = c::frame_count.get();
    for index in 0..count as usize {
        let place = c::entry(&c::frame_rows, index);
        let mut row = place.get();
        if row.id == id
            && u32::from(row.site) == site
            && u32::from(row.flag) == flag
            && u32::from(row.ask) == ask
            && u32::from(row.result) == result
        {
            row.count = row.count.wrapping_add(1);
            place.set(row);
            return;
        }
    }
    if count as usize >= NOCT_LOOK_FRAME {
        c::look_overflow.set(c::look_overflow.get().wrapping_add(1));
        return;
    }
    c::frame_count.set(count + 1);
    c::entry(&c::frame_rows, count as usize).set(Lookup {
        tick: 0,
        id,
        count: 1,
        site: site as u8,
        flag: flag as u8,
        ask: ask as u8,
        result: result as u8,
    });
}

/// Claim a ring index before storing each ticked copy, preserving first-observation order.
pub fn flush(tick: u64) {
    for index in 0..c::frame_count.get() as usize {
        let mut row = c::entry(&c::frame_rows, index).get();
        row.tick = tick;
        let at = c::add_lookup().wrapping_sub(1) as u64;
        c::entry(&c::look_ring, (at % LOOK_ROWS) as usize).set(row);
    }
    c::frame_count.set(0);
}
