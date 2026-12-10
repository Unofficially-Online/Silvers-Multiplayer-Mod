//! X4's own bytes for other modules' pins: while the sites are ours, a pin over one reads X4's bytes (core/gate.c's
//! pin readers ask here).
use x4::Address;
use x4::data::image as x4_image;

use super::c_api;
use super::sites_encode::{site_at, site_bytes, site_size};
use super::state::STATE;
use super::types::SITES;

/// Site i overlaps the range [start, start + bytes) (C's pointer compares).
fn overlaps_site(i: u32, start: usize, bytes: usize) -> bool {
    let p = site_at(i).value();
    p < start.wrapping_add(bytes) && p + site_size(i) as usize > start
}

/// The range at `source` overlaps one of our sites while they are ours (fnot_overlaps).
pub fn overlaps(source: Address, bytes: usize) -> bool {
    let start = source.value();
    let base = c_api::image_base().value();
    let end = x4::image::address(x4_image::rva::END).value();
    if !STATE.installed.is_set() || base == 0 || start.wrapping_add(bytes) <= base || start >= end {
        return false;
    }
    (0..SITES).any(|i| overlaps_site(i, start, bytes))
}

/// X4's bytes of our sites into `copy`, a copy of the range at `source` (fnot_unpatch_copy).
pub fn unpatch_copy(source: Address, copy: &mut [u8]) {
    let bytes = copy.len();
    if !overlaps(source, bytes) {
        return;
    }
    let start = source.value();
    for i in 0..SITES {
        if !overlaps_site(i, start, bytes) {
            continue;
        }
        let was = site_bytes(i, false);
        let p = site_at(i).value();
        for (j, &b) in was.iter().enumerate().take(site_size(i) as usize) {
            let at = p + j;
            if at >= start && at < start + bytes {
                copy[at - start] = b;
            }
        }
    }
}
