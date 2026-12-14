//! The saver's documents for the join package: "v1|a:<hex key>=<hex value>,...|b:..." (udv_state, udv_hex).
use x4::data::game_client;
use x4::{Address, Ordering};

use super::documents_read::{child, children, document, item};
use super::state::STATE;
use super::types::VALUE_BYTES;

/// Lowercase hex digits.
const HEX: &[u8; 16] = b"0123456789abcdef";

/// A 0-ended text as hex at `at` of `out` (two digits a byte, each pair 0-ended as snprintf leaves it): false
/// when it does not fit (udv_hex). `byte(i)` is the text's byte i.
pub fn hex(out: &mut [u8], at: &mut usize, mut byte: impl FnMut(usize) -> u8) -> bool {
    let mut i = 0;
    loop {
        let b = byte(i);
        if b == 0 {
            return true;
        }
        if *at + 3 > out.len() {
            return false;
        }
        out[*at] = HEX[usize::from(b >> 4)];
        out[*at + 1] = HEX[usize::from(b & 15)];
        out[*at + 2] = 0;
        *at += 2;
        i += 1;
    }
}

/// X4's 0-ended text at `text`, byte i (a plain load, as C's loop reads it).
pub fn x4_byte(text: Address) -> impl FnMut(usize) -> u8 {
    move |i| text.offset(i).load_plain::<u8>()
}

/// Our 0-ended buffer's byte i.
pub fn own_byte(text: &[u8]) -> impl FnMut(usize) -> u8 + '_ {
    move |i| text[i]
}

/// One document's keys after "|a:" or "|b:": false when a child cannot be read or the text does not fit.
fn document_encode(doc: Address, out: &mut [u8], at: &mut usize, value: &mut [u8]) -> bool {
    let (items, count) = children(doc);
    for i in 0..count {
        // every earlier child was kept (a failed one ends the text)
        let kept = i;
        let read = match item(items, i) {
            Some(element) => child(element, value),
            None => return false,
        };
        let Some(name) = read.name.filter(|_| read.ok) else {
            return false;
        };
        if kept != 0 && *at + 1 < out.len() {
            out[*at] = b',';
            *at += 1;
        }
        if !hex(out, at, x4_byte(name)) || *at + 1 >= out.len() {
            return false;
        }
        out[*at] = b'=';
        *at += 1;
        if !hex(out, at, own_byte(value)) {
            return false;
        }
        STATE.counts.saved_keys.fetch_add(1, Ordering::SeqCst);
    }
    true
}

/// Both documents as text into `out`: its length, 0 when it does not fit or a document cannot be read
/// (udv_state).
pub fn state(out: &mut [u8]) -> i32 {
    if out.len() < 8 {
        return 0;
    }
    out[..2].copy_from_slice(b"v1");
    let mut at = 2usize;
    let docs = [game_client::USERDATA, game_client::USERDATA_SIGNED];
    // C's malloc'd value buffer
    let mut value = [0u8; VALUE_BYTES];
    for (d, &which) in docs.iter().enumerate() {
        if at + 3 >= out.len() {
            return 0;
        }
        out[at] = b'|';
        out[at + 1] = if d != 0 { b'b' } else { b'a' };
        out[at + 2] = b':';
        at += 3;
        if !document_encode(document(which), out, &mut at, &mut value) {
            return 0;
        }
    }
    if at >= out.len() {
        return 0;
    }
    out[at] = 0;
    at as i32
}
