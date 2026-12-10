//! A fault inside a scope: what it was ("<entry>_fault:<rva>") and how the code got there (registers, the
//! exception's information, a chain of up to 24 frames), as the guard's filter (pres_fault_filter).
use core::ffi::c_char;

use x4::guard::{ExceptionInfo, Verdict};
use x4::{Address, CText, Cell, Register, Row, image};

use super::c_api::{self, VPL_IMAGE_SPAN};
use super::state::{FAULT_DETAIL_BYTES, FAULT_TEXT_BYTES, STATE};

/// Windows' EXCEPTION_ACCESS_VIOLATION.
const ACCESS_VIOLATION: u32 = 0xc000_0005;
/// Frames the chain shows at most (C's PRES_CHAIN_MAX).
pub const CHAIN_MAX: u32 = 24;

/// Whether an address lies in X4's image: at or above its base and within its span (9.00 RVA below the span).
fn in_image(base: Address, at: Address) -> bool {
    at >= base && image::rva900_of(at) < VPL_IMAGE_SPAN
}

/// A built text into a state char array: the bytes up to and with the end C's snprintf wrote (the rest as it was).
fn store_text<const N: usize>(cell: &Cell<[c_char; N]>, bytes: &[u8; N], length: usize) {
    let end = length.min(N - 1);
    for (i, byte) in bytes.iter().enumerate().take(end + 1) {
        cell.set_at(i, *byte as c_char);
    }
}

/// The registers, the exception's information and the frame chain into the fault detail (pres_fault_describe).
fn write_detail(info: &ExceptionInfo) {
    let base = c_api::image_base();
    let mut bytes = [0u8; FAULT_DETAIL_BYTES];
    let mut row = Row::begin(&mut bytes);
    let address = if info.parameter_count() > 1 { info.parameter(1) as u64 } else { 0 };
    let write = if info.parameter_count() > 0 { info.parameter(0) as u64 } else { 0 };
    row.append_text("addr=").append_hex_u64(address).append_text(" write=").append_u64(write);
    row.append_text(" rcx=").append_hex_u64(info.register(Register::Rcx)).append_text(" rdx=");
    row.append_hex_u64(info.register(Register::Rdx))
        .append_text(" rbx=")
        .append_hex_u64(info.register(Register::Rbx));
    row.append_text(" rsi=").append_hex_u64(info.register(Register::Rsi)).append_text(" rdi=");
    row.append_hex_u64(info.register(Register::Rdi))
        .append_text(" r8=")
        .append_hex_u64(info.register(Register::R8));
    row.append_text(" r9=").append_hex_u64(info.register(Register::R9)).append_text(" chain=");
    let mut walk = info.frames();
    let mut frame = 0;
    while frame < CHAIN_MAX && !row.is_empty() && row.fits() && walk.rip() != 0 {
        let rip = Address::new(walk.rip() as usize);
        row.append_text(if frame != 0 { ">" } else { "" });
        if in_image(base, rip) {
            row.append_hex_u64(image::rva900_of(rip) as u64);
        } else {
            row.append_text("@").append_hex_u64(rip.value() as u64);
        }
        if !walk.step() {
            break;
        }
        frame += 1;
    }
    let length = row.len();
    store_text(&STATE.fault_detail, &bytes, length);
}

/// The scope guards' filter: an access violation is taken, its text "<entry>_fault:<rva or address>" and its
/// detail written; anything else searches on (pres_fault_filter).
pub fn filter(info: &ExceptionInfo, entry: CText) -> Verdict {
    if info.code() != ACCESS_VIOLATION {
        return Verdict::Search;
    }
    let at = info.address();
    let base = c_api::image_base();
    let shown = if in_image(base, at) { image::rva900_of(at) as u64 } else { at.value() as u64 };
    let mut bytes = [0u8; FAULT_TEXT_BYTES];
    let mut row = Row::begin(&mut bytes);
    row.append_ctext(entry).append_text("_fault:").append_hex_u64(shown);
    let length = row.len();
    store_text(&STATE.fault_text, &bytes, length);
    write_detail(info);
    Verdict::Handle
}

/// The filter of the anchor move in the pass (pres_anchor_check's "anchors").
pub fn anchors(info: &ExceptionInfo) -> Verdict {
    filter(info, CText::of(c"anchors"))
}
