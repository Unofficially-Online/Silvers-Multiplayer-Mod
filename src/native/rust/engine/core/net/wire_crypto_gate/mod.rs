//! Wire crypto (gate): the gate's relay path through the wire crypto. Unarmed, datagrams go as they are; armed,
//! every datagram is sealed, every report signed and every permit's signatures checked; forged or replayed
//! datagrams are dropped, an authentic invalid one stops (106). The handshake (HELLO/WELCOME, NGKEYREQ/NGKEYS) runs
//! before the first report. Turn on: gate.wire_crypto(credential) before the start (native_gate_wire_crypto);
//! protocols 3 and 4, not with peer links. History: docs/native/history/wire_crypto.md
mod c_api;
mod credential_arm;
mod datagrams_decode;
mod datagrams_encode;
mod decimal_decode;
mod handshake_resolve;
mod keys_verify;
mod permits_verify;
mod random_read;
mod reports_encode;
mod state;
mod status_write;
mod types;
