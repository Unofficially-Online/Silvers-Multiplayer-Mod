//! The reload branch's two 8-byte words (C's UIRH_ORIGINAL, UIRH_PATCHED in ui_reload_hold/types.h).

/// X4's bytes at the branch: `74 0e | e8 d8 34 0b 00 | c6` (je 9fe771; call ab1c40; mov byte ...).
pub const ORIGINAL: u64 = 0xc600_0b34_d8e8_0e74;
/// Ours: `eb 0e` (jmp 9fe771) in place of the je, the rest as X4's.
pub const PATCHED: u64 = 0xc600_0b34_d8e8_0eeb;
