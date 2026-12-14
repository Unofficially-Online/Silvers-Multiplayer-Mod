//! The two call sites' count, the length of a call through its import, the call's opcode and the status buffer.

/// The sites: Sleep's call after a Jolt job (0), SetEvent's call at the end of a read of the ignore map (1).
pub const SITES: usize = 2;
/// `call [rip+disp32]`'s length: what a site switches (C's six bytes).
pub const SITE_BYTES: usize = 6;
/// `call [rip+disp32]`'s two opcode bytes, the start of a site both as X4's and as ours.
pub const CALL_INDIRECT: [u8; 2] = [0xff, 0x15];
/// The Lua status method's buffer (`char out[256]`).
pub const STATUS_BYTES: usize = 256;
