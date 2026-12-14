//! The live regions and a store swapped in place, byte by byte (no allocation, no temporary block).
use core::ffi::c_int;

use x4::Address;

use super::c_api;
use super::regions_read::{in_mask, region_byte};

/// live <-> `store` for the selected classes, in table order (vpl_exchange): the bytes, -1 when a region has no
/// place, does not fit, or the store's length is not the block's. Plain loads and stores, as C's.
pub fn exchange(base_at: Address, player: Address, cls_mask: u32, store: &mut [u8]) -> c_int {
    let mut n = 0usize;
    for region in c_api::regions() {
        if !in_mask(region, cls_mask) {
            continue;
        }
        let size = region.size as usize;
        if region_byte(region, base_at, player, 0).is_null() || n + size > store.len() {
            return -1;
        }
        for j in 0..region.size {
            let at = region_byte(region, base_at, player, j);
            let live = at.load_plain::<u8>();
            at.store_plain::<u8>(store[n + j as usize]);
            store[n + j as usize] = live;
        }
        n += size;
    }
    if n == store.len() { n as c_int } else { -1 }
}
