//! What the sync view keeps. The main thread writes; the UI thread's status row reads without a lock (as C).
use core::ffi::c_char;

use x4::Cell;

use super::types::TEXT_MAX_BYTES;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The fields after `<slot>|` as the relay sent them, 0-terminated (written by decode_datagram, reset).
    pub text: Cell<[c_char; TEXT_MAX_BYTES]>,
    /// NGSYNC datagrams taken (decode_datagram, reset).
    pub count: Cell<u64>,
    /// Ours, but too long or with other characters (decode_datagram, reset).
    pub refused: Cell<u64>,
    /// GetTickCount64 of the last one taken (decode_datagram, reset).
    pub at_ms: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    text: Cell::new([0; TEXT_MAX_BYTES]),
    count: Cell::new(0),
    refused: Cell::new(0),
    at_ms: Cell::new(0),
};
