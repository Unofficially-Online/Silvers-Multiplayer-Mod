//! Where an address is, as a line says it: an X4 RVA, module+offset, or @address (C's crash_note_where).
use x4::{Address, Row, image, os};

use super::c_api::{self, VPL_IMAGE_SPAN};
use super::types::{PATH_UNITS, WHERE_BYTES};

/// The place of `address` into `out`: an X4 RVA in hex, else module-leaf+offset, else @address.
pub fn at(address: Address, out: &mut [u8; WHERE_BYTES]) {
    let base = c_api::image_base();
    let mut row = Row::begin(out);
    if !base.is_null() && address >= base && image::rva900_of(address) < VPL_IMAGE_SPAN {
        row.append_hex_u64(image::rva900_of(address) as u64);
        return;
    }
    if let Some(module) = os::module_of(address) {
        let mut name = [0u16; PATH_UNITS];
        if os::module_file_name(module, &mut name) != 0 {
            let leaf = leaf_text(&name);
            let offset = (address.value() as u64).wrapping_sub(module.value() as u64);
            row.append_chars(&leaf).append_text("+").append_hex_u64(offset);
            return;
        }
    }
    row.append_text("@").append_hex_u64(address.value() as u64);
}

/// The file name after the last separator of a module's path as narrow bytes (a unit above 255 as a '?').
fn leaf_text(name: &[u16; PATH_UNITS]) -> [u8; PATH_UNITS] {
    let mut leaf = 0;
    for (index, &unit) in name.iter().enumerate() {
        if unit == 0 {
            break;
        }
        if unit == u16::from(b'\\') || unit == u16::from(b'/') {
            leaf = index + 1;
        }
    }
    let mut text = [0u8; PATH_UNITS];
    for (slot, &unit) in text.iter_mut().zip(name[leaf..].iter().take_while(|&&unit| unit != 0)) {
        *slot = u8::try_from(unit).unwrap_or(b'?');
    }
    text
}
