//! One recorded export call as a row of the open click's record: "name<tab>argument...<newline>".
use core::ffi::c_char;

use x4::Address;

use super::c_api::{self, FACTION_STRING_MAX};
use super::digits_write::{write_i64, write_u64};
use super::state::STATE;
use super::types::{RECORD_MAX, ROW_BYTES, WARE_MAX};

/// One argument's text, a tab first (C's snprintf of "\t%lld", "\t%llu", "\t%u" or "\t%s"); None when the call
/// cannot be recorded (a string the rows cannot carry).
fn argument(letter: u8, value: u64, piece: &mut [u8; 1 + WARE_MAX]) -> Option<usize> {
    piece[0] = b'\t';
    match letter {
        b'q' => {
            let mut digits = [0u8; 21];
            let length = write_i64(value as i64, &mut digits);
            piece[1..1 + length].copy_from_slice(&digits[..length]);
            Some(1 + length)
        }
        b'I' | b'Q' => {
            let mut digits = [0u8; 20];
            let start = write_u64(value, &mut digits);
            let length = digits.len() - start;
            piece[1..1 + length].copy_from_slice(&digits[start..]);
            Some(1 + length)
        }
        b'b' => {
            piece[1] = if value & 0xff != 0 { b'1' } else { b'0' };
            Some(2)
        }
        _ => {
            let mut text = [0u8; FACTION_STRING_MAX + 1];
            let mut length = 0u32;
            let at = Address::new(value as usize);
            if at.is_null() || !c_api::faction_cstr(at, &mut text, &mut length) || length == 0 {
                return None;
            }
            let length = length as usize;
            if length > WARE_MAX {
                return None;
            }
            // A tab or a newline would break the rows.
            if text[..length].iter().any(|&c| c < 0x20) {
                return None;
            }
            piece[1..1 + length].copy_from_slice(&text[..length]);
            Some(1 + length)
        }
    }
}

/// One call `c` into the open scope's record: true when a row was added, false when it does not fit (a string
/// the rows cannot carry, no room), so the click is refused whole (uiinv_record_call).
pub fn record_call(c: usize, frame: Address) -> bool {
    let mut row = [0u8; ROW_BYTES];
    let name = c_api::call_name(c).bytes().expect("uiinv_calls name");
    let spec = c_api::call_spec(c).bytes().expect("uiinv_calls spec");
    let shown = name.len().min(ROW_BYTES - 1);
    row[..shown].copy_from_slice(&name[..shown]);
    let mut n = name.len();
    for (i, &letter) in spec.iter().enumerate() {
        if n == 0 {
            break;
        }
        let value = c_api::guard_arg(frame, i as u32);
        if n + 24 >= ROW_BYTES {
            return false;
        }
        let mut piece = [0u8; 1 + WARE_MAX];
        let Some(more) = argument(letter, value, &mut piece) else { return false };
        if n + more >= ROW_BYTES {
            return false;
        }
        row[n..n + more].copy_from_slice(&piece[..more]);
        n += more;
    }
    let length = STATE.record_length.get() as usize;
    if n == 0 || length + n + 1 >= RECORD_MAX {
        return false;
    }
    STATE.record.with_mut(|record| {
        for (k, &byte) in row[..n].iter().enumerate() {
            record[length + k] = byte as c_char;
        }
        record[length + n] = b'\n' as c_char;
        record[length + n + 1] = 0;
    });
    STATE.record_length.set((length + n + 1) as u32);
    true
}

/// Purchase limits shared with the Lua codec.
#[cfg(test)]
mod tests {
    use super::*;
    use crate::players::inventory::ui_inventory::types::RECORD_ITEMS;

    /// Keep the final NUL inside the record even with maximum length names.
    #[test]
    fn longest_purchase_leaves_room_for_the_terminator() {
        let money = b"AddPlayerMoney\t-9223372036854775808\n".len();
        let item = b"LearnBlueprint\t".len() + WARE_MAX + 1;
        assert!(money + RECORD_ITEMS * item < RECORD_MAX);
    }
}
