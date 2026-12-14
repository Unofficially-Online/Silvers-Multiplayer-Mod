//! What the C unit sees of the wire while C code still reads it (tools/dev/rust_shell.py).
use x4::c::*;

use super::state::PROPOSAL_ANY;
use super::{
    BLOB_ROW_BYTES, COMMAND_ROW_BYTES, PERMIT_MAX, Proposal, decode_blobs, decode_inputs, is_blob_length,
    is_command, is_hex, types,
};

/// A C string argument C reads with strlen (NULL ends the process, as C's fault would).
fn text<'a>(at: *const c_char, name: &str) -> &'a [u8] {
    cstr(at).expect(name)
}

/// gate_blob_span: NULL, length, then every byte, in C's order; nothing is read past `length`.
fn blob_span(at: *const c_char, length: usize) -> bool {
    !at.is_null() && is_blob_length(length) && is_hex(slice(at.cast::<u8>(), length))
}

/// The permit's `length` bytes; None for NULL. A length no permit has is answered 0 by the module before any byte
/// is read, so its bytes are left empty here.
fn permit_bytes<'a>(reply: *const c_char, length: usize) -> Option<&'a [u8]> {
    if reply.is_null() {
        return None;
    }
    Some(if length < PERMIT_MAX as usize { slice(reply.cast::<u8>(), length) } else { &[] })
}

/// The own proposal: None for NULL, Any for gate_proposal_any's address (compared as C compares the pointers),
/// else its text read with strlen.
fn proposal_of<'a>(proposal: *const c_char) -> Option<Proposal<'a>> {
    if proposal.is_null() {
        None
    } else if proposal == field_pointer::<[c_char; 1], _>(&PROPOSAL_ANY).cast_const().cast::<c_char>() {
        Some(Proposal::Any)
    } else {
        Some(Proposal::Own(text(proposal, "proposal")))
    }
}

/// One of the caller's 9-byte command rows; None for NULL (the module ends the process where C would write it).
fn command_row<'a>(at: *mut c_char) -> Option<&'a mut [c_char; COMMAND_ROW_BYTES]> {
    slice_mut(at, COMMAND_ROW_BYTES).try_into().ok()
}

x4::c_api! {
    module "core/net/wire" prefix x4wire;
    hubs {
        gate_proposal_any: [c_char; 1] = PROPOSAL_ANY;
    }
    functions {
        fn gate_command_valid(s: *const c_char) -> c_int =
            flag(cstr_bounded(s, COMMAND_ROW_BYTES).is_some_and(is_command));
        fn gate_permit_inputs(reply: *const c_char, prefix: *const c_char, slot: c_uint, proposal: *const c_char,
                              first: *mut c_char, second: *mut c_char) -> c_int = {
            let prefix = text(prefix, "prefix");
            decode_inputs(text(reply, "reply"), prefix, slot, cstr(proposal), command_row(first),
                                 command_row(second)).code()
        };
        fn gate_blob_span(s: *const c_char, n: usize) -> c_int = flag(blob_span(s, n));
        fn gate_blob_valid(s: *const c_char, n: usize) -> c_int =
            flag(blob_span(s, n) && slice(s.cast::<u8>(), n + 1)[n] == 0);
        fn gate_permit_blobs(reply: *const c_char, length: usize, prefix: *const c_char, slot: c_uint,
                             clients: c_uint, proposal: *const c_char, blobs: *mut [c_char; 481]) -> c_int =
            decode_blobs(text(prefix, "prefix"), permit_bytes(reply, length), length, slot, clients,
                                proposal_of(proposal), |count| slice_mut(blobs.cast::<[c_char; BLOB_ROW_BYTES]>(), count))
            .code();
    }
    constants {
        GATE_CLIENTS_MAX = types::CLIENTS_MAX;
        GATE_BLOB_HEX_MAX = types::BLOB_HEX_MAX;
        GATE_STATE_MAX = types::STATE_MAX;
        GATE_PERMIT_MAX = types::PERMIT_MAX;
        GATE_LOOKAHEAD_MAX = types::LOOKAHEAD_MAX;
        GATE_FORWARD_MAX = types::FORWARD_MAX;
    }
}
