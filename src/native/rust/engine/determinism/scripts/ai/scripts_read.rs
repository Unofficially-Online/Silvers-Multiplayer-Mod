//! Read the MSVC string through the supplied callback, including a second read for an inline name.
use x4::Address;
use x4::c::Reader;
use x4::data::{ai_script, ai_script_context, std_string};

use super::c_api;
use super::types::NAME_BYTES;

/// A pointer or size from the header already read in one operation.
fn word(header: &[u8; 32], at: usize) -> usize {
    usize::from_le_bytes(header[at..at + 8].try_into().expect("string header word"))
}

/// Read into the caller's buffer before checking the alphabet. A rejected name stays in that buffer.
pub fn name(reader: Reader, context: Address, out: Address) -> Option<u64> {
    let script = Address::new(reader.read::<usize>(context.offset(ai_script_context::SCRIPT))?);
    if script.is_null() {
        return None;
    }
    let name = script.offset(ai_script::NAME);
    let header = reader.read::<[u8; 32]>(name)?;
    let size = word(&header, std_string::SIZE);
    let capacity = word(&header, std_string::CAPACITY);
    if size == 0 || size >= NAME_BYTES || capacity < size || capacity > 4096 {
        return None;
    }
    let data = if capacity < std_string::proposed::INLINE_CAPACITY_10 as usize {
        name
    } else {
        Address::new(word(&header, 0))
    };
    if !c_api::copy_name(reader, data, out, size) {
        return None;
    }
    out.offset(size).store_plain(0u8);
    let mut hash = 14695981039346656037u64;
    for i in 0..size {
        let byte = out.offset(i).load_plain::<u8>();
        if !byte.is_ascii_graphic() || byte == b'|' {
            return None;
        }
        hash = (hash ^ u64::from(byte)).wrapping_mul(1099511628211);
    }
    Some(hash)
}
