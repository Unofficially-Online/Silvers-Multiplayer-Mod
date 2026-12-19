//! Peer-to-peer paths, a drop's harvest (protocol 5 extension 3, docs/LOCKSTEP-NSLOT-WIRE.txt P2P): before the relay
//! drops a silent slot it asks every other client for the copies of that slot it holds from the drop tick on
//! (NGP2PHAVE), as a client may have run ticks on direct copies the relay never got. The answer (NGP2PHAD, on the
//! relay socket) names each copy taken into a tick (the run ring) or held for one (the copies ring), in order and
//! without a gap; the relay forwards the union as its own copies and drops the slot past the newest one, so every
//! tick a client ran on a direct copy is one the permits confirm.
use x4::Row;

use super::c_api::{clients, own_slot, session_token, wire_send};
use super::copies_resolve::text_of;
use super::directs_read::{admit, decimal};
use super::heads_encode::{encode_head, usable};
use super::paths_punch::DIRECT_BYTES;
use super::state::STATE;
use super::types::{FWD_RING, HEAD_BYTES, RING};
use crate::core::net::wire::BLOB_ROW_BYTES;

/// At most this many copies go in one answer (the run ring and the copies ring together).
pub const HAVE_MAX: u64 = RING as u64 + FWD_RING as u64;

/// NGP2PHAVE|5|<token>|<this slot>|<s>|<from>: NGP2PHAD|5|<token>|<this slot>|<s>|<from>|<count>|<index>|<blob> per
/// copy of s from <from> on (count 0: one row, no blob); asked again, the same answer. Malformed: refused.
pub fn answer_have(text: &[u8]) {
    let mut head = [0u8; HEAD_BYTES];
    let h = encode_head("NGP2PHAVE", &mut head);
    let Some(head) = usable(&head, h) else {
        return;
    };
    let Some((s, from)) = have_fields(text, head, clients(), own_slot()) else {
        STATE.p2p_refused.bump();
        return;
    };
    let i = (s - 1) as usize;
    let mut blob = [0u8; BLOB_ROW_BYTES];
    let count = contiguous(from, |t| held(i, t, &mut blob));
    if count == 0 {
        send_had(s, from, 0, 0, &[]);
        return;
    }
    for index in 0..count {
        if held(i, from.wrapping_add(index), &mut blob) {
            send_had(s, from, count, index, &blob);
        }
    }
}

/// NGP2PHAVE's fields past `head` (`NGP2PHAVE|5|<token>|<this slot>|`): (s, from), s another slot 1..clients.
pub fn have_fields(text: &[u8], head: &[u8], clients: u32, own: u32) -> Option<(u32, u64)> {
    let (s, _, after) = admit(text, head, clients, own)?;
    let (from, n) = decimal(after)?;
    (n == after.len()).then_some((s, from))
}

/// How many proposal ticks from `from` on are held, one after another, without a gap (at most HAVE_MAX).
pub fn contiguous(from: u64, mut held: impl FnMut(u64) -> bool) -> u64 {
    let mut count = 0;
    while count < HAVE_MAX && from.checked_add(count).is_some_and(&mut held) {
        count += 1;
    }
    count
}

/// Slot i+1's copy of proposal tick t into `out` (0-terminated): from a tick that ran on it (the run ring), else from
/// the copies ring. False: neither holds it (or it is the empty input of a dropped slot).
fn held(i: usize, t: u64, out: &mut [u8; BLOB_ROW_BYTES]) -> bool {
    *out = [0; BLOB_ROW_BYTES];
    let bit = 1u32 << i;
    let ran = STATE.runs.with_mut(|runs| {
        let run =
            runs.iter().find(|r| r.source == t && r.gap == 0 && r.mask & bit == 0 && r.blobs[i][0] != 0);
        run.is_some_and(|r| fill(out, text_of(&r.blobs[i])))
    });
    ran || STATE.copies.with_mut(|all| {
        let f = &all[(t % u64::from(FWD_RING)) as usize];
        f.used != 0 && f.source == t && f.have & bit != 0 && fill(out, text_of(&f.blobs[i]))
    })
}

/// Copies a held copy's text into `out` (its 0 kept): true when it is not empty.
fn fill(out: &mut [u8; BLOB_ROW_BYTES], text: &[core::ffi::c_char]) -> bool {
    for (to, &c) in out.iter_mut().zip(text) {
        *to = c as u8;
    }
    !text.is_empty() && text.len() < BLOB_ROW_BYTES
}

/// One NGP2PHAD row to the relay (the report socket, as NGP2PRTT).
fn send_had(s: u32, from: u64, count: u64, index: u64, blob: &[u8]) {
    let mut out = [0u8; DIRECT_BYTES];
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("NGP2PHAD|5|").append_ctext(session_token()).append_text("|").append_uint(own_slot());
        row.append_text("|").append_uint(s).append_text("|").append_u64(from);
        row.append_text("|").append_u64(count);
        row.append_text("|").append_u64(index).append_text("|").append_chars(blob);
        row.length()
    };
    let n = usize::try_from(n).unwrap_or(0);
    if n > 0 && n < out.len() {
        wire_send(&out[..n]);
    }
}

/// The relay's question: this slot under the session token, another slot, a canonical tick, nothing after it.
#[test]
fn a_have_is_read_only_for_this_slot_and_another_one() {
    let head = b"NGP2PHAVE|5|tok|3|";
    assert_eq!(have_fields(b"NGP2PHAVE|5|tok|3|2|140", head, 3, 3), Some((2, 140)));
    assert_eq!(have_fields(b"NGP2PHAVE|5|bad|3|2|140", head, 3, 3), None); // another token
    assert_eq!(have_fields(b"NGP2PHAVE|5|tok|1|2|140", head, 3, 3), None); // for another slot
    assert_eq!(have_fields(b"NGP2PHAVE|5|tok|3|3|140", head, 3, 3), None); // this slot itself
    assert_eq!(have_fields(b"NGP2PHAVE|5|tok|3|2|0140", head, 3, 3), None); // not canonical
    assert_eq!(have_fields(b"NGP2PHAVE|5|tok|3|2|140|x", head, 3, 3), None); // more after the tick
}

/// The answer stops at the first tick not held: a client runs ticks in order, so every one it ran is in it.
#[test]
fn the_answer_is_the_held_copies_without_a_gap() {
    assert_eq!(contiguous(140, |t| (140..145).contains(&t) || t == 147), 5);
    assert_eq!(contiguous(140, |_| false), 0);
    assert_eq!(contiguous(0, |_| true), HAVE_MAX);
    assert_eq!(contiguous(u64::MAX, |_| true), 1);
}
