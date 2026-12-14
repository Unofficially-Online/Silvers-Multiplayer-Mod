//! The stub: `sete al; mov rcx,&cell; or al,[rcx]; ret`. Al and the zero flag as X4's bytes leave them, the cell
//! ORed in; X4's code after it loads al and rcx again before it reads them.
use x4::Address;

use super::types::STUB_BYTES;

/// The stub's bytes for the cell at `cell` (pfppl_write).
pub fn stub_bytes(cell: Address) -> [u8; STUB_BYTES] {
    let mut p = [0u8; STUB_BYTES];
    p[..5].copy_from_slice(&[0x0f, 0x94, 0xc0, 0x48, 0xb9]); // sete al; mov rcx,
    p[5..13].copy_from_slice(&(cell.value() as u64).to_le_bytes()); // &cell
    p[13..].copy_from_slice(&[0x0a, 0x01, 0xc3]); // or al,[rcx]; ret
    p
}
