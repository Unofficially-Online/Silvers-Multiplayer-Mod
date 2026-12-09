//! Wire: the relay's permits checked and copied out, and the wire's size limits.
//! A permit carries every client's sealed input for a tick. Protocol 2 has two 8-hex commands; protocol 3 and later
//! carry one opaque lowercase-hex blob per client, 2..8 clients (sessions run 4 or 5, which use these blobs).
//! Always on: every permit goes through here. A changed own proposal fails closed (stop 56 in the callers).
//! History: docs/native/history/wire.md
mod blobs_verify;
pub mod c_api;
mod permits_decode;
mod state;
mod types;

pub use blobs_verify::{is_blob_length, is_command, is_hex, is_hex_digit};
pub use permits_decode::{decode_blobs, decode_inputs};
pub use state::PROPOSAL_ANY;
pub use types::{
    BLOB_HEX_MAX, BLOB_ROW_BYTES, CLIENTS_MAX, COMMAND_HEX, COMMAND_ROW_BYTES, FORWARD_MAX, LOOKAHEAD_MAX,
    PERMIT_MAX, PermitAnswer, Proposal, STATE_MAX,
};
