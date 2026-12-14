//! What deflate keeps: the chunk size (tests set it) and the CRC-32 table, built once by the first gzip (any writer
//! thread; the flag as C's volatile long, no lock, as C).
use x4::{AtomicI32, Cell};

use super::types::CHUNK_BYTES;

/// The module's state (C's deflate.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The input bytes of one chunk (gzd_chunk_bytes; tests make it small).
    pub chunk_bytes: Cell<usize>,
    /// The CRC-32 table, eight bytes a step: row 0 the byte table, row t the byte t places further.
    pub crc_table: Cell<[[u32; 256]; 8]>,
    /// 1 once the table is built.
    pub crc_ready: AtomicI32,
}

/// The one state.
pub static STATE: State = State {
    chunk_bytes: Cell::new(CHUNK_BYTES),
    crc_table: Cell::new([[0; 256]; 8]),
    crc_ready: AtomicI32::new(0),
};
