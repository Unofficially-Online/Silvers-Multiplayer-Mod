//! A Drop click as the family's event: DropInventory's arguments in the Lua codec's bytes (kind 3; the item
//! count; nil or the lockbox; each ware as a string and its amount as a double).
use core::ffi::CStr;

use x4::Address;

use super::c_api::{self, EVENT_MAX, FACTION_STRING_MAX, WareAmount};
use super::types::{DROP_WARES, KIND_DROP, TAG_NIL, TAG_NUMBER, TAG_STRING, WARE_MAX};

/// The codec's string at out[n..]: the new length, 0 when it does not fit (uiinv_put_string).
fn put_string(out: &mut [u8], n: usize, text: &[u8], length: usize) -> usize {
    if length > WARE_MAX || n + 2 + length > EVENT_MAX {
        return 0;
    }
    out[n] = TAG_STRING;
    out[n + 1] = length as u8;
    out[n + 2..n + 2 + length].copy_from_slice(&text[..length]);
    n + 2 + length
}

/// The codec's number (a double, as Lua writes it) at out[n..]: the new length, 0 when it does not fit
/// (uiinv_put_number).
fn put_number(out: &mut [u8], n: usize, value: f64) -> usize {
    if n + 9 > EVENT_MAX {
        return 0;
    }
    out[n] = TAG_NUMBER;
    out[n + 1..n + 9].copy_from_slice(&value.to_le_bytes());
    n + 9
}

/// DropInventory's arguments as a kind 3 event in `out`: its length, or why the family does not carry the call
/// (uiinv_drop_event). `out` is written only past the first check, as C's.
pub fn drop_event(
    lockbox: Address,
    wares: Address,
    count: u64,
    out: &mut [u8],
) -> Result<usize, &'static CStr> {
    let mut text = [0u8; FACTION_STRING_MAX + 1];
    let mut length = 0u32;
    let mut n = 2;
    if count == 0 || count > DROP_WARES || wares.is_null() {
        return Err(c"wares");
    }
    out[0] = KIND_DROP;
    out[1] = (1 + 2 * count) as u8;
    if lockbox.is_null() {
        out[n] = TAG_NIL;
        n += 1;
    } else {
        let put = c_api::faction_cstr(lockbox, &mut text, &mut length) && length != 0 && {
            n = put_string(out, n, &text, length as usize);
            n != 0
        };
        if !put {
            return Err(c"lockbox");
        }
    }
    for i in 0..count as usize {
        // C's read_local of one UIWareAmount (its pointer, its int32 amount, 4 bytes of padding).
        let Some(entry) = wares.offset(i * size_of::<WareAmount>()).read::<[u8; 16]>() else {
            return Err(c"ware");
        };
        let ware = Address::new(u64::from_le_bytes(entry[0..8].try_into().expect("8 bytes")) as usize);
        let amount = i32::from_le_bytes(entry[8..12].try_into().expect("4 bytes"));
        if ware.is_null() || !c_api::faction_cstr(ware, &mut text, &mut length) || length == 0 {
            return Err(c"ware");
        }
        if amount < 1 {
            return Err(c"amount");
        }
        n = put_string(out, n, &text, length as usize);
        if n == 0 {
            return Err(c"too_long");
        }
        n = put_number(out, n, f64::from(amount));
        if n == 0 {
            return Err(c"too_long");
        }
    }
    Ok(n)
}
