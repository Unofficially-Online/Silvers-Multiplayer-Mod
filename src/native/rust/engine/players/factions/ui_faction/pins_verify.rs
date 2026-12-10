//! The pins: the managers' layout, the creates' counters and owners and the entity's settings, still as studied.
use core::ffi::CStr;

use super::c_api;
use super::state::STATE;

/// Every pin of the table holds; checked once and remembered, the first miss's RVA in pin_failed_rva
/// (uifac_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        for pin in c_api::pin_entries() {
            if !ok {
                break;
            }
            let mut text = [0u8; 128];
            let sha = sha_text(pin.sha.bytes().expect("uifac_pin.sha"), &mut text);
            ok = x4::mem::hash_ok_at(x4::image::p(pin.rva), pin.size, sha);
            if !ok {
                c_api::set_pin_failed_rva(pin.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}

/// The pin's hash text, NUL-ended in `buffer` (64 hex digits fit).
fn sha_text<'a>(bytes: &[u8], buffer: &'a mut [u8; 128]) -> &'a CStr {
    buffer[..bytes.len()].copy_from_slice(bytes);
    buffer[bytes.len()] = 0;
    CStr::from_bytes_with_nul(&buffer[..=bytes.len()]).expect("uifac_pin.sha")
}
