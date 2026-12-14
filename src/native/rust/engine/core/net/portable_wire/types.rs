//! Capacities and response codes shared with the portable frame barrier.
/// Largest canonical payload accepted by the state message.
pub const FRAME_MAX: usize = 4096;
/// Capacity reserved for the complete hexadecimal message.
pub const PACKET_MAX: usize = 8448;
/// Last permitted fixture tick.
pub const LAST_TICK: u32 = 120;
/// Capacity including the reply terminator.
pub const REPLY_BYTES: usize = 256;

/// The result the waiting barrier uses to decide whether to issue, stop or retry.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(i32)]
pub enum Reply {
    /// A corrupt message addressed to this client.
    Invalid = -1,
    /// A stale reply or a packet for another client.
    Ignore = 0,
    /// Permission to issue the next step.
    Go = 1,
    /// An orderly end at the agreed tick.
    Stop = 2,
    /// The peer reported a failure.
    Failed = 3,
    /// The peer acknowledged the terminal receipt.
    Closed = 4,
}

/// The checked session token and its endpoint.
pub struct Identity<'a> {
    /// Exactly 32 lower-case hexadecimal digits.
    pub token: &'a [u8],
    /// Windows uses slot one and Linux slot two.
    pub slot: u32,
}

impl Identity<'_> {
    /// The two fixture slots always have distinct platforms.
    pub fn platform(&self) -> &'static [u8] {
        if self.slot == 1 { b"windows" } else { b"linux" }
    }
}
