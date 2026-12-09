//! A macro's ID as text (C's ll_macro_name; also order_canon.h's), and the length of a zero-ended name buffer.
use x4::Address;
use x4::data::{r#macro, std_string};

use super::types::StdString;

/// The macro ID (an MSVC std::string at the macro's name) into `out`, zero-ended and cut to `out.len() - 1`
/// bytes; its length, 0 when unreadable (then `out[0]` is 0). One guarded read of the string, one of its heap text.
pub fn read_macro_name(macro_object: Address, out: &mut [u8]) -> usize {
    out[0] = 0;
    if macro_object.is_null() {
        return 0;
    }
    let Some(text) = macro_object.offset(r#macro::NAME).read::<StdString>() else {
        return 0;
    };
    if text.size == 0 || text.capacity < text.size {
        return 0;
    }
    let cap = out.len();
    let n = if text.size < (cap - 1) as u64 { text.size as usize } else { cap - 1 };
    if text.capacity <= u64::from(std_string::proposed::INLINE_CAPACITY) {
        if text.size > u64::from(std_string::proposed::INLINE_CAPACITY) {
            return 0;
        }
        out[..n].copy_from_slice(&text.head[..n]);
    } else {
        let mut pointer = [0u8; 8];
        pointer.copy_from_slice(&text.head[..8]);
        let heap = Address::new(u64::from_le_bytes(pointer) as usize);
        if !heap.read_into(&mut out[..n]) {
            out[0] = 0;
            return 0;
        }
    }
    out[n] = 0;
    n
}

/// The bytes of a zero-ended name before its zero (the whole buffer when it has none).
pub fn name_text(name: &[u8]) -> &[u8] {
    let end = name.iter().position(|&b| b == 0).unwrap_or(name.len());
    &name[..end]
}
