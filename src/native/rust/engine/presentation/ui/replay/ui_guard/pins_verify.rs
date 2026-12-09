//! The pin check: every entry's prefix bytes as the running build has them, and the pin of its first bytes.
//! Checked once and cached; a mismatch names pin_failed_rva.
use x4::{Address, image};

use super::c_api;
use super::state::STATE;

/// The `length` bytes at `at` equal those at `expected` (C's `!memcmp(at, expected, length)`, plain reads).
pub fn verify_bytes(at: Address, expected: Address, length: usize) -> bool {
    (0..length).all(|k| at.offset(k).load_plain::<u8>() == expected.offset(k).load_plain::<u8>())
}

/// Every entry pinned (uiguard_pins): the first failure's RVA into pin_failed_rva, the answer cached.
pub fn verify_pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        let mut i = 0;
        while ok && i < c_api::guard_count() {
            let rva = c_api::entry_rva(i);
            let prefix = c_api::entry_prefix(i);
            ok = (5..=16).contains(&prefix)
                && verify_bytes(image::address(rva), c_api::entry_bytes(i), usize::from(prefix))
                && c_api::entry_pin_ok(i) != 0;
            if !ok {
                c_api::set_pin_failed(rva);
            }
            i += 1;
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
