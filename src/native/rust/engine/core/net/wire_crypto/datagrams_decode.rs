//! Sealed datagrams read: the header check, the tag check and decryption, and the replay window (RFC 6479
//! style, 1,024 counters below the highest seen; it moves only after the tag checked).
use x4::crypto::{self, AeadContext};

use super::bytes_decode::read_le64;
use super::keys_compute::compute_subkey;
use super::types::{
    HEADER_BYTES, KEY_BYTES, Key, OVERHEAD_BYTES, PLAIN_MAX, Rx, SID_BYTES, TAG_BYTES, WINDOW, WINDOW_WORDS,
};

/// True when `input` is at least a header and tag long and its header names `k`'s fields (C's wc_header_matches).
pub fn is_header_of(input: &[u8], k: &Key) -> bool {
    input.len() >= OVERHEAD_BYTES
        && &input[..4] == b"X4C1"
        && input[4] == k.channel
        && input[5] == k.sender
        && input[6] == k.receiver
        && input[7] == k.generation
}

/// Checks the tag under `k` and decrypts into `plain` (C's wc_open_key; None = NULL): true when authentic, then
/// `plain_n` and `counter` get the size and counter. A bad tag wipes `plain[0..size)`.
pub fn decode_with_key(
    k: Option<&Key>,
    sid: Option<&[u8; SID_BYTES]>,
    input: Option<&[u8]>,
    plain: Option<&mut [u8]>,
    plain_n: Option<&mut usize>,
    counter: Option<&mut u64>,
) -> bool {
    let (Some(k), Some(sid), Some(input), Some(plain)) = (k, sid, input, plain) else {
        return false;
    };
    let n = input.len();
    if !is_header_of(input, k) || n - OVERHEAD_BYTES > plain.len() || n - OVERHEAD_BYTES > PLAIN_MAX {
        return false;
    }
    let c = read_le64(&input[8..]);
    let size = n - OVERHEAD_BYTES;
    let mut key = [0u8; KEY_BYTES];
    let mut ad = [0u8; SID_BYTES + HEADER_BYTES];
    let mut ctx = AeadContext::zeroed();
    compute_subkey(k, c.wrapping_shr(k.epoch_shift), &mut key);
    ad[..SID_BYTES].copy_from_slice(sid);
    ad[SID_BYTES..].copy_from_slice(&input[..HEADER_BYTES]);
    let nonce: [u8; 12] = input[4..16].try_into().expect("nonce");
    ctx.init_ietf(&key, &nonce);
    let mac: &[u8; TAG_BYTES] = input[n - TAG_BYTES..].try_into().expect("mac");
    let good = ctx.read(&mut plain[..size], mac, &ad, &input[HEADER_BYTES..HEADER_BYTES + size]);
    ctx.wipe();
    crypto::wipe(&mut key);
    if !good {
        crypto::wipe(&mut plain[..size]);
        return false;
    }
    if let Some(plain_n) = plain_n {
        *plain_n = size;
    }
    if let Some(counter) = counter {
        *counter = c;
    }
    true
}

/// The window's word and bit of counter `c`.
fn window_place(c: u64) -> (usize, u64) {
    ((c / 64) as usize % WINDOW_WORDS, 1u64 << (c % 64))
}

/// True when counter `c` may still be opened: newer than the top, or inside the window and not yet seen
/// (C's wc_window_fresh).
pub fn is_fresh(r: &Rx, c: u64) -> bool {
    if r.any == 0 || c > r.top {
        return true;
    }
    if r.top - c >= WINDOW {
        return false;
    }
    let (word, bit) = window_place(c);
    r.bits[word] & bit == 0
}

/// Marks counter `c` seen, moving the top up to it and clearing the counters passed over (C's wc_window_mark).
pub fn write_mark(r: &mut Rx, c: u64) {
    if r.any == 0 {
        r.bits = [0; WINDOW_WORDS];
        r.top = c;
        r.any = 1;
    } else if c > r.top {
        if c - r.top >= WINDOW {
            r.bits = [0; WINDOW_WORDS];
        } else {
            // The loop mirrors its C twin (wire_crypto.h, wc_window_mark).
            let mut i = r.top.wrapping_add(1);
            while i <= c {
                let (word, bit) = window_place(i);
                r.bits[word] &= !bit;
                i = i.wrapping_add(1);
            }
        }
        r.top = c;
    }
    let (word, bit) = window_place(c);
    r.bits[word] |= bit;
}

/// The answer of `decode_datagram` (C's 1 / 0 / -1).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Opened {
    /// 1: opened.
    Opened,
    /// 0: not authentic for this stream (dropped).
    NotAuthentic,
    /// -1: a replay or older than the window (dropped before decryption).
    Replayed,
}

/// Opens a datagram of the stream `r` (C's wc_open; None = NULL): counts forged, replayed and opened.
pub fn decode_datagram(
    r: Option<&mut Rx>,
    sid: Option<&[u8; SID_BYTES]>,
    input: Option<&[u8]>,
    plain: Option<&mut [u8]>,
    plain_n: Option<&mut usize>,
) -> Opened {
    let Some(r) = r else {
        return Opened::NotAuthentic;
    };
    let Some(input) = input.filter(|input| is_header_of(input, &r.k)) else {
        r.forged += 1;
        return Opened::NotAuthentic;
    };
    if !is_fresh(r, read_le64(&input[8..])) {
        r.replayed += 1;
        return Opened::Replayed;
    }
    let mut c = 0u64;
    if !decode_with_key(Some(&r.k), sid, Some(input), plain, plain_n, Some(&mut c)) {
        r.forged += 1;
        return Opened::NotAuthentic;
    }
    write_mark(r, c);
    r.opened += 1;
    Opened::Opened
}

impl Opened {
    /// C's answer: 1, 0 or -1.
    pub fn code(self) -> i32 {
        match self {
            Opened::Opened => 1,
            Opened::NotAuthentic => 0,
            Opened::Replayed => -1,
        }
    }
}
