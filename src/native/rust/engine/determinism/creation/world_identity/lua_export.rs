//! gate.key_of, the inverse of gate.runtime_of (world_created): the Lua-global relay sends component
//! arguments as keys.
use x4::c::c_int;
use x4::lua::Lua;

use super::keys_compute::key;

/// Hex digits of a runtime ID or key.
const HEX_DIGITS: usize = 16;

/// 16 lower-case hex digits as a number; None for any other text.
fn hex16(text: &[u8]) -> Option<u64> {
    if text.len() != HEX_DIGITS {
        return None;
    }
    let mut value = 0u64;
    for &c in text {
        let digit = match c {
            b'0'..=b'9' => c - b'0',
            b'a'..=b'f' => c - b'a' + 10,
            _ => return None,
        };
        value = (value << 4) | u64::from(digit);
    }
    Some(value)
}

/// `value` as 16 lower-case hex digits (C's "%016llx").
fn hex_text(value: u64) -> [u8; HEX_DIGITS] {
    let mut out = [0u8; HEX_DIGITS];
    for (i, digit) in out.iter_mut().enumerate() {
        let nibble = ((value >> (4 * (HEX_DIGITS - 1 - i))) & 0xf) as u8;
        *digit = if nibble < 10 { b'0' + nibble } else { b'a' + nibble - 10 };
    }
    out
}

/// key_of(runtime ID, 16 hex): the portable key (16 hex), or nil when the object has none (C's lua_key_of).
pub fn key_of(lua: &mut Lua) -> c_int {
    let runtime = lua.text(1).and_then(hex16).unwrap_or(0);
    let portable = if runtime != 0 { key(runtime).0 } else { 0 };
    if portable == 0 {
        lua.push_nil();
    } else {
        lua.push_text(&hex_text(portable));
    }
    1
}
