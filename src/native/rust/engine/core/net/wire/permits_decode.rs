//! The relay's permits read and copied out: protocol 2's two commands, protocol 3's blob per client.
//! Checks in C's order; the caller's rows are written only when the answer is Copied.
use ::core::ffi::c_char;

use super::blobs_verify::{is_blob_length, is_command, is_hex};
use super::types::{
    BLOB_ROW_BYTES, CLIENTS_MAX, COMMAND_HEX, COMMAND_ROW_BYTES, PERMIT_MAX, PermitAnswer, Proposal,
};

/// Protocol 2 (`<prefix>|XXXXXXXX|YYYYYYYY`, gate_permit_inputs): both commands out when the own slot's is `proposal`.
/// `proposal` and the rows are used only past the permit's checks, where C uses them (None there ends the process).
pub fn decode_inputs(
    reply: &[u8],
    prefix: &[u8],
    slot: u32,
    proposal: Option<&[u8]>,
    first: Option<&mut [c_char; COMMAND_ROW_BYTES]>,
    second: Option<&mut [c_char; COMMAND_ROW_BYTES]>,
) -> PermitAnswer {
    let n = prefix.len();
    if !reply.starts_with(prefix) || reply.len() != n + 18 || reply[n] != b'|' || reply[n + 9] != b'|' {
        return PermitAnswer::NotThis;
    }
    let a = &reply[n + 1..n + 1 + COMMAND_HEX];
    let b = &reply[n + 10..n + 10 + COMMAND_HEX];
    if !is_command(a) || !is_command(b) || !(1..=2).contains(&slot) {
        return PermitAnswer::NotThis;
    }
    let own = if slot == 1 { a } else { b };
    if own != proposal.expect("proposal") {
        return PermitAnswer::OtherProposal;
    }
    write_row(first.expect("first"), a);
    write_row(second.expect("second"), b);
    PermitAnswer::Copied
}

/// Protocol 3 and later (gate_permit_blobs): `<prefix>` then `|blob` per client, ending exactly at `length`.
/// `reply`: the permit's `length` bytes (None: NULL); `rows(clients)` is asked for only once every check passed.
pub fn decode_blobs<'r>(
    prefix: &[u8],
    reply: Option<&[u8]>,
    length: usize,
    slot: u32,
    clients: u32,
    proposal: Option<Proposal<'_>>,
    rows: impl FnOnce(usize) -> &'r mut [[c_char; BLOB_ROW_BYTES]],
) -> PermitAnswer {
    let n = prefix.len();
    let (Some(reply), Some(proposal)) = (reply, proposal) else {
        return PermitAnswer::NotThis;
    };
    if !(2..=CLIENTS_MAX).contains(&clients)
        || !(1..=clients).contains(&slot)
        || length >= PERMIT_MAX as usize
        || length < n
        || reply[..n] != *prefix
    {
        return PermitAnswer::NotThis;
    }
    let mut at = n;
    let mut spans = [(0usize, 0usize); CLIENTS_MAX as usize];
    for span in spans.iter_mut().take(clients as usize) {
        if at >= length || reply[at] != b'|' {
            return PermitAnswer::NotThis;
        }
        at += 1;
        let start = at;
        while at < length && reply[at] != b'|' {
            at += 1;
        }
        *span = (start, at - start);
        if !is_blob_length(at - start) || !is_hex(&reply[start..at]) {
            return PermitAnswer::NotThis;
        }
    }
    if at != length {
        return PermitAnswer::NotThis;
    }
    if let Proposal::Own(own) = proposal {
        let (start, size) = spans[slot as usize - 1];
        if size != own.len() || reply[start..start + size] != *own {
            return PermitAnswer::OtherProposal;
        }
    }
    let rows = rows(clients as usize);
    for (i, &(start, size)) in spans.iter().take(clients as usize).enumerate() {
        write_row(rows.get_mut(i).expect("blobs"), &reply[start..start + size]);
    }
    PermitAnswer::Copied
}

/// Copies `text` into the front of `row` and ends it with a 0 (C's memcpy then `row[size] = 0`).
fn write_row<const N: usize>(row: &mut [c_char; N], text: &[u8]) {
    for (to, &byte) in row.iter_mut().zip(text) {
        // The same byte; C's char is signed.
        *to = byte as c_char;
    }
    row[text.len()] = 0;
}
