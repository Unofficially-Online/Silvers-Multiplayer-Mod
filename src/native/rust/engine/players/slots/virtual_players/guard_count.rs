//! Each pass's guard-page diff: undeclared bytes that changed (counted, remembered by bit) and the neighbours
//! whose bytes changed (one count per pass); the region bytes and the reentry flag are skipped.
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::{GUARD_COUNT, NEIGHBOURS, PAGE};

/// The guard pages compared with the last pass and kept (vpl_guard_pass); an unreadable page counts a read failure.
pub fn guard_pass(base_at: Address) {
    let mut moved = [0u8; NEIGHBOURS];
    for (g, page_rva) in (0..GUARD_COUNT).map(|g| (g, c_api::guard_page(g))) {
        let mut page = [0u8; PAGE];
        if !c_api::sample_into(image::address_in(base_at, page_rva), &mut page) {
            STATE.read_failures.bump();
            continue;
        }
        if STATE.guard_have.get() != 0 {
            for (i, &byte) in page.iter().enumerate() {
                let owner = STATE.guard_declared.at2(g, i);
                if owner == 1 || byte == STATE.guard_prev.at2(g, i) {
                    continue;
                }
                if owner >= 2 {
                    moved[usize::from(owner - 2)] = 1;
                    continue;
                }
                let bits = STATE.guard_ever.at2(g, i >> 3);
                if (bits >> (i & 7)) & 1 == 0 {
                    STATE.guard_ever.set_at2(g, i >> 3, bits | (1u8 << (i & 7)));
                }
                STATE.undeclared_changes.bump();
            }
        }
        STATE.guard_prev.with_mut(|prev| prev[g] = page);
    }
    for (k, &one) in moved.iter().enumerate() {
        STATE.neighbour_changes.set_at(k, STATE.neighbour_changes.at(k).wrapping_add(u64::from(one)));
    }
    STATE.guard_have.set(1);
}
