//! Canonical frame and receipt sizes, wire results and the physical guard read by the Windows pass.
/// Space for one resampled canonical frame.
pub const FRAME_BYTES: usize = 4096;
/// Space for an encoded state message.
pub const PACKET_BYTES: usize = 8448;
/// Last tick with a reserved hold record.
pub const TICK_LIMIT: u32 = 120;
/// Minimum interval between retransmissions.
pub const WAIT_MS: u64 = 100;
/// Gate reason for portable transport failure.
pub const STOP_FAILURE: u32 = 76;
/// Gate reason for an orderly stop.
pub const STOP_NORMAL: u32 = 1;
/// Malformed reply for this endpoint.
pub const INVALID: i32 = -1;
/// Unrelated or stale datagram.
pub const IGNORE: i32 = 0;
/// Permission to release the next frame.
pub const GO: i32 = 1;
/// Orderly stop at the agreed tick.
pub const STOP: i32 = 2;
/// Peer failure notification.
pub const FAILED: i32 = 3;
/// Acknowledgement of the final receipt.
pub const CLOSED: i32 = 4;

/// Read and write bank selectors from the world pass.
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct Banks {
    /// Current read bank.
    pub read: u32,
    /// Current write bank.
    pub write: u32,
}

/// The physical guards sampled separately from the canonical frame.
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct Hold {
    /// Game clock bits.
    pub game: u64,
    /// Real clock bits.
    pub real: u64,
    /// Unpaused clock bits.
    pub unpaused: u64,
    /// Speed bits at capture.
    pub speed: u64,
    /// Frame caller identity.
    pub frame: usize,
    /// Address of the current game table.
    pub table: usize,
    /// Value of the loading flag.
    pub loading: u32,
    /// Both bank selectors at the same sample.
    pub banks: Banks,
}
