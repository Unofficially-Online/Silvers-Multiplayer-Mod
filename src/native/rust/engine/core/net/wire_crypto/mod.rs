//! Wire crypto: sealed and signed lockstep traffic: handshake, sealed datagrams, signed inputs and permits.
//! It only lays out bytes and composes Monocypher 4.0.2 calls (x4::crypto: ChaCha20-Poly1305, Ed25519, X25519,
//! BLAKE2b). Users: the gates (wire_crypto_gate), the peer links and the tests; the relay library stays C.
//! Turn on: native_gate_wire_crypto = 'x4c1:...' and the relay's --wire-crypto. No host state.
//! History: docs/native/history/wire_crypto.md
mod bytes_decode;
mod bytes_encode;
pub mod c_api;
mod credential_decode;
mod datagrams_decode;
mod datagrams_encode;
mod handshake_decode;
mod handshake_encode;
mod keys_compute;
mod peers_decode;
mod peers_encode;
mod records_encode;
mod records_verify;
mod roster_verify;
mod selftest_verify;
mod types;

pub use bytes_decode::{hex_value, is_zero, read_le64, unhex};
pub use bytes_encode::{write_domain, write_le16, write_le64};
pub use credential_decode::decode_credential;
pub use datagrams_decode::{Opened, decode_datagram, decode_with_key, is_fresh, is_header_of, write_mark};
pub use datagrams_encode::{encode_seal, write_header};
pub use handshake_decode::decode_welcome;
pub use handshake_encode::{encode_hello, encode_welcome, encode_welcome_message};
pub use keys_compute::{
    compute_hello_mac, compute_key, compute_peer_key, compute_rx, compute_session_keys, compute_slot_psk,
    compute_subkey, compute_tx,
};
pub use peers_decode::{PeerOuts, decode_peer_datagram};
pub use peers_encode::encode_peer_datagram;
pub use records_encode::{
    compute_permit_source, encode_permit_message, encode_permit_signature, encode_record,
    encode_record_signature, encode_records_begin, encode_records_end, encode_records_slot,
};
pub use records_verify::{verify_permit, verify_record};
pub use roster_verify::verify_roster;
pub use selftest_verify::{is_known_answer, verify_selftest};
pub use types::*;
