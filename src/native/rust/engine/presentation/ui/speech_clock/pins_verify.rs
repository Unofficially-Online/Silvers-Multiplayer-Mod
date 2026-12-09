//! The pins: X4's four instructions still read or write the unpaused clock (their opcode and displacement).
use x4::data::timer_base;
use x4::image;

use super::types::{CLOCK_SITES, INSTRUCTION_BYTES, OPCODE_BYTES};

/// Whether every site still holds its opcode and a displacement that names the clock (C: sclock_pins).
pub fn pins() -> bool {
    for site in CLOCK_SITES {
        let Some(code) = image::address(site.rva).read::<[u8; 8]>() else {
            return false;
        };
        if code[..OPCODE_BYTES] != site.opcode {
            return false;
        }
        let displacement = i32::from_le_bytes([code[4], code[5], code[6], code[7]]);
        if image::rel(site.rva + INSTRUCTION_BYTES, displacement)
            != timer_base::global::UNPAUSED_REAL_TIME.rva
        {
            return false;
        }
    }
    true
}
