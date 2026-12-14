//! The region block read: its size per class mask, each region's bytes where the running build keeps them, the
//! block gathered in table order, and its FNV-1a hashes (a pointer region by its component's portable identity).
use core::ffi::c_int;

use x4::data::component;
use x4::{Address, image};

use super::c_api;
use super::types::{FNV_OFFSET, FNV_PRIME, Region, base, class};

/// The region's class is in the mask (C's `cls_mask >> r->cls & 1u`).
pub fn in_mask(region: &Region, cls_mask: u32) -> bool {
    cls_mask.checked_shr(u32::from(region.cls)).unwrap_or(0) & 1 != 0
}

/// Bytes of the regions of the selected classes (vpl_block_bytes).
pub fn block_bytes(cls_mask: u32) -> c_int {
    let n: u32 =
        c_api::regions().iter().filter(|r| in_mask(r, cls_mask)).map(|r| r.size).fold(0, u32::wrapping_add);
    n as c_int
}

/// Byte `j` of a region (vpl_region_byte; j = 0 is vpl_region_at): an image byte where the running build keeps
/// it (x4/build_table.h maps every byte), NULL for a player region without a player.
pub fn region_byte(region: &Region, base_at: Address, player: Address, j: u32) -> Address {
    if region.base == base::IMAGE {
        image::address_in(base_at, region.offset.wrapping_add(j))
    } else if player.is_null() {
        Address::NULL
    } else {
        player.offset(region.offset.wrapping_add(j) as usize)
    }
}

/// The regions of the selected classes, in table order, live -> `out` (vpl_gather): the bytes, -1 when a region
/// has no place, does not fit or a byte is unreadable.
pub fn gather(base_at: Address, player: Address, cls_mask: u32, out: &mut [u8]) -> c_int {
    let mut n = 0usize;
    for region in c_api::regions() {
        if !in_mask(region, cls_mask) {
            continue;
        }
        let size = region.size as usize;
        if region_byte(region, base_at, player, 0).is_null() || n + size > out.len() {
            return -1;
        }
        for j in 0..region.size {
            match c_api::sample_byte(region_byte(region, base_at, player, j)) {
                Some(byte) => out[n + j as usize] = byte,
                None => return -1,
            }
        }
        n += size;
    }
    n as c_int
}

/// FNV-1a of `data` continuing from `h` (vpl_fnv).
pub fn fnv(data: &[u8], h: u64) -> u64 {
    data.iter().fold(h, |h, &byte| (h ^ u64::from(byte)).wrapping_mul(FNV_PRIME))
}

/// One region's bytes into a hash (vpl_region_hash): a pointer region by its component's portable ID (0 for none,
/// 1 without one), so clients compare what it points to, not where.
pub fn region_hash(region: &Region, bytes: &[u8], h: u64) -> u64 {
    if region.pointer == 0 {
        return fnv(&bytes[..region.size as usize], h);
    }
    let mut word = [0u8; 8];
    word.copy_from_slice(&bytes[..8]);
    let object = Address::new(u64::from_le_bytes(word) as usize);
    let mut portable = 0u64;
    if !object.is_null() {
        portable = match object.offset(component::RUNTIME_ID.offset).read::<u64>() {
            Some(runtime) if runtime != 0 => c_api::world_identity_portable(runtime),
            _ => 0,
        };
    }
    if !object.is_null() && portable == 0 {
        portable = 1;
    }
    fnv(&portable.to_le_bytes(), h)
}

/// The FNV-1a of the live SIM block, None when it cannot be gathered (vpl_sim_hash).
pub fn sim_hash(base_at: Address, player: Address) -> Option<u64> {
    let mut block = [0u8; super::types::BLOCK_MAX];
    let n = gather(base_at, player, 1 << class::SIM, &mut block);
    (n >= 0).then(|| fnv(&block[..n as usize], FNV_OFFSET))
}
