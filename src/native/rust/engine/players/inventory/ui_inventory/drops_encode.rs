//! A Drop click as the family's event: DropInventory's arguments in the Lua codec's bytes (kind 3; the item
//! count; nil or the lockbox; each ware as a string and its amount as a double).
use core::ffi::CStr;

use x4::Address;

use super::c_api::{self, DropPiece, EVENT_FIT, EVENT_MAX, FACTION_STRING_MAX, WareAmount};
use super::types::{
    DROP_WARES, DROP_WARES_MAX, KIND_DROP, KIND_DROP_PART, TAG_FALSE, TAG_NIL, TAG_NUMBER, TAG_STRING,
    TAG_TRUE, WARE_MAX,
};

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

/// Read one UIWareAmount, including its string, without trusting a game pointer.
fn read_ware(
    wares: Address,
    i: usize,
    text: &mut [u8; FACTION_STRING_MAX + 1],
) -> Result<(usize, i32), &'static CStr> {
    let mut length = 0;
    // C's read_local of one UIWareAmount (its pointer, its int32 amount, 4 bytes of padding).
    let Some(entry) = wares.offset(i * size_of::<WareAmount>()).read::<[u8; 16]>() else {
        return Err(c"ware");
    };
    let ware = Address::new(u64::from_le_bytes(entry[0..8].try_into().expect("8 bytes")) as usize);
    let amount = i32::from_le_bytes(entry[8..12].try_into().expect("4 bytes"));
    if ware.is_null() || !c_api::faction_cstr(ware, text, &mut length) || length == 0 {
        return Err(c"ware");
    }
    Ok((length as usize, amount))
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
        let (length, amount) = read_ware(wares, i, &mut text)?;
        if amount < 1 {
            return Err(c"amount");
        }
        n = put_string(out, n, &text, length);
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

/// One whole string and amount, kept together across part boundaries.
#[derive(Clone, Copy)]
struct Ware {
    /// The name and amount in the replay codec.
    bytes: [u8; WARE_MAX + 11],
    /// Number of bytes to append for this ware.
    len: usize,
}

impl Ware {
    /// Scratch space before the name and amount have been checked.
    const EMPTY: Self = Self { bytes: [0; WARE_MAX + 11], len: 0 };

    /// Validate the name and amount before publishing any event.
    fn encode(name: &[u8], amount: i32) -> Result<Self, &'static CStr> {
        if name.len() > WARE_MAX {
            return Err(c"too_long");
        }
        if amount < 1 {
            return Err(c"amount");
        }
        let mut ware = Self::EMPTY;
        let n = put_string(&mut ware.bytes, 0, name, name.len());
        ware.len = put_number(&mut ware.bytes, n, f64::from(amount));
        Ok(ware)
    }

    /// Append a validated ware at an already fitted position.
    fn append(&self, piece: &mut DropPiece, pos: usize) -> usize {
        let end = pos + self.len;
        piece.data[pos..end].copy_from_slice(&self.bytes[..self.len]);
        end
    }
}

/// Reserve the largest suffix that fits with the count and lockbox, then send the prefix in order.
fn split(wares: &[Ware], lockbox: &[u8], out: &mut [DropPiece]) -> usize {
    let mut first = wares.len();
    let mut size = 2 + 9 + lockbox.len();
    let min_first = wares.len().saturating_sub(DROP_WARES as usize);
    while first > min_first && size + wares[first - 1].len <= EVENT_FIT {
        first -= 1;
        size += wares[first].len;
    }
    let mut events = 0;
    let mut at = 0;
    while at < first {
        let part = &mut out[events];
        part.data[0] = KIND_DROP_PART;
        part.data[2] = if events == 0 { TAG_TRUE } else { TAG_FALSE };
        let start = at;
        let mut n = 3;
        while at < first && at - start < DROP_WARES as usize && n + wares[at].len <= EVENT_FIT {
            n = wares[at].append(part, n);
            at += 1;
        }
        part.data[1] = (1 + 2 * (at - start)) as u8;
        part.length = n as u32;
        events += 1;
    }
    let last = &mut out[events];
    last.data[0] = KIND_DROP;
    last.data[1] = (2 + 2 * (wares.len() - first)) as u8;
    let mut n = put_number(&mut last.data, 2, first as f64);
    last.data[n..n + lockbox.len()].copy_from_slice(lockbox);
    n += lockbox.len();
    for ware in &wares[first..] {
        n = ware.append(last, n);
    }
    last.length = n as u32;
    events + 1
}

/// A short drop keeps its exact wire bytes. Long drops are validated and sized before the first push.
pub fn drop_events(
    lockbox: Address,
    wares: Address,
    count: u64,
    out: &mut [DropPiece],
) -> Result<usize, &'static CStr> {
    if count == 0 || wares.is_null() {
        return Err(c"wares");
    }
    if count > DROP_WARES_MAX as u64 {
        return Err(c"too_many");
    }
    if count <= DROP_WARES {
        let mut single = [0; EVENT_MAX];
        match drop_event(lockbox, wares, count, &mut single) {
            Ok(n) if n <= EVENT_FIT => {
                out[0].data[..n].copy_from_slice(&single[..n]);
                out[0].length = n as u32;
                return Ok(1);
            }
            Err(reason) if reason != c"too_long" => return Err(reason),
            _ => {}
        }
    }
    let mut text = [0; FACTION_STRING_MAX + 1];
    let mut length = 0;
    let mut prefix = [TAG_NIL; WARE_MAX + 2];
    let mut n = 1;
    if !lockbox.is_null() {
        let valid = c_api::faction_cstr(lockbox, &mut text, &mut length);
        if !valid || length == 0 || length as usize > WARE_MAX {
            return Err(c"lockbox");
        }
        n = put_string(&mut prefix, 0, &text, length as usize);
    }
    let mut items = [Ware::EMPTY; DROP_WARES_MAX];
    let items = &mut items[..count as usize];
    for (i, item) in items.iter_mut().enumerate() {
        let (len, amount) = read_ware(wares, i, &mut text)?;
        *item = Ware::encode(&text[..len], amount)?;
    }
    Ok(split(items, &prefix[..n], out))
}

/// Wire examples shared with the native drop tests.
#[cfg(test)]
mod tests {
    use super::*;
    use crate::players::inventory::ui_inventory::types::DROP_EVENTS;

    /// A lockbox and eight long wares need two parts and one final event.
    #[test]
    fn long_drop_keeps_ware_order_and_one_final_lockbox() {
        let mut out = [c_api::EMPTY_PIECE; DROP_EVENTS];
        let mut items = [Ware::EMPTY; 8];
        for (i, item) in items.iter_mut().enumerate() {
            *item = Ware::encode(b"inv_a_ware_with_a_long_name", i as i32 + 1).unwrap();
        }
        assert_eq!(split(&items, b"\x04\x03box", &mut out), 3);
        assert_eq!(&out[0].data[..3], &[KIND_DROP_PART, 9, TAG_TRUE]);
        assert_eq!(&out[1].data[..3], &[KIND_DROP_PART, 3, TAG_FALSE]);
        assert_eq!(&out[2].data[..3], &[KIND_DROP, 8, TAG_NUMBER]);
        assert_eq!(&out[2].data[3..11], &5.0f64.to_le_bytes());
        assert_eq!(&out[2].data[13..16], b"box");
        assert_eq!(&out[2].data[122..130], &8.0f64.to_le_bytes());
    }

    /// The maximum selection fits even with a full length lockbox.
    #[test]
    fn longest_names_fit_and_excess_length_or_zero_amount_fails() {
        let mut out = [c_api::EMPTY_PIECE; DROP_EVENTS];
        let items = [Ware::encode(&[b'a'; WARE_MAX], i32::MAX).unwrap(); DROP_WARES_MAX];
        let n = split(&items, &[0; WARE_MAX + 2], &mut out);
        assert_eq!(n, 33);
        assert!(out[..n].iter().all(|part| part.length as usize <= EVENT_FIT));
        assert_eq!(Ware::encode(&[b'a'; WARE_MAX + 1], 1).err(), Some(c"too_long"));
        assert_eq!(Ware::encode(b"a", 0).err(), Some(c"amount"));
    }
}
