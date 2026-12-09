//! What the gate's wire crypto keeps: the state record C reads and its three datagram buffers. The main thread
//! uses everything; arm_credential runs on the UI thread before the start (as C).
use x4::Cell;

use super::types::{INPUT_BYTES, KEYS_TEXT_BYTES, OUTPUT_BYTES, Wcg};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The record C neighbours and tests read under the name `wcg`.
    pub wcg: Wcg,
    /// A received relay datagram before it is opened (receive_datagram, resolve_handshake; C's wcg_in).
    pub input: Cell<[u8; INPUT_BYTES]>,
    /// A sealed datagram before it is sent (send_datagram; C's wcg_out).
    pub output: Cell<[u8; OUTPUT_BYTES]>,
    /// The opened datagrams while the handshake waits for NGKEYS (resolve_handshake; C's static text).
    pub keys_text: Cell<[u8; KEYS_TEXT_BYTES]>,
}

/// The one state.
pub static STATE: State = State {
    wcg: Wcg::new(),
    input: Cell::new([0; INPUT_BYTES]),
    output: Cell::new([0; OUTPUT_BYTES]),
    keys_text: Cell::new([0; KEYS_TEXT_BYTES]),
};
