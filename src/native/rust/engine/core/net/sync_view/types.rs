//! The sync view's sizes.

/// Bytes of the kept verdict text, its 0 included (C's SYNC_VIEW_TEXT_MAX).
pub const TEXT_MAX_BYTES: usize = 400;
/// Bytes of the datagram head this client answers to, its 0 included (C's `char head[64]`).
pub const HEAD_BYTES: usize = 64;
