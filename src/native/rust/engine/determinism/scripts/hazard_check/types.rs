//! The module's own numbers (X4's are facts).

/// The slots of the per-place counters: 0 (no place) and the player timer's table (PT_OBJECTS).
pub const INDEXES: usize = 10;
/// X4's own value for "check now" (its constructor's).
pub const CHECK_NOW: f64 = -1.0;
/// How close a music hold must be to real time to be moved onto it.
pub const HOLD_TIE: f64 = 1e-6;
/// The tick rate when the gate has none set.
pub const DEFAULT_TICK_HZ: u32 = 30;
/// A click interval above this means the last check warned (X4 writes -1.0 outside warning distance).
pub const WARNED_ABOVE: f64 = -0.9999;
/// Bytes of the six-byte load pilot_death rewrites at the signal post (mov rdx,rsi; mov rcx,rdi).
pub const POST_BYTES: usize = 6;
/// Bytes of the click's sound call pilot_death rewrites.
pub const CLICK_BYTES: usize = 5;
/// X4's bytes at the signal post's load.
pub const POST_ORIGINAL: [u8; POST_BYTES] = [0x48, 0x8b, 0xd6, 0x48, 0x8b, 0xcf];
