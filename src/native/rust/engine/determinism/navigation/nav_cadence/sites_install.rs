//! The branch sites written: one 16-byte compare-and-swap of the aligned block holding each (the sites are not
//! 2-byte aligned).
use x4::patch;

use super::c_api;
use super::sites_read::read_value;
use super::state::STATE;
use super::types::{BLOCK, SITES};

/// Site `i` from `expected` to `value` in one CAS of its 16-byte block; false when the site's two bytes leave the
/// block, the protection cannot be raised, or the site does not hold `expected` (C's nav_cadence_swap).
pub fn swap(i: usize, expected: u16, value: u16) -> bool {
    let rva = STATE.sites.at(i).rva;
    if rva & (BLOCK - 1) > BLOCK - 2 {
        return false;
    }
    patch::swap_block(c_api::image_base(), rva, &expected.to_le_bytes(), &value.to_le_bytes())
}

/// Every site `armed_mode` changes, from X4's branch to ours; on a refusal the sites done so far are put back
/// (C's nav_cadence_install_sites).
pub fn install_sites(armed_mode: i32) -> bool {
    for i in 0..SITES {
        let value = read_value(i, armed_mode);
        let original = STATE.sites.at(i).original;
        if value == original {
            continue;
        }
        if !swap(i, original, value) {
            for j in 0..i {
                let _ = swap(j, read_value(j, armed_mode), STATE.sites.at(j).original);
            }
            return false;
        }
    }
    true
}
