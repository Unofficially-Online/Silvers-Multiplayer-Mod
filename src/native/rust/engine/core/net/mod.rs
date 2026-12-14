//! The wire: relay transport, lookahead, NAT, crypto glue (src/native/engine/core/net).
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Modules (one line each, sorted).
pub mod adaptive;
pub mod lookahead;
pub mod nat;
pub mod peer;
pub mod portable_state;
pub mod portable_transport;
pub mod portable_windows;
pub mod portable_wire;
pub mod sync_view;
pub mod wire;
pub mod wire_crypto;
pub mod wire_crypto_gate;
