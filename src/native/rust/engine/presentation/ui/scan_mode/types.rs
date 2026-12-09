//! The module's numbers: X4's two constants of the deep scan (pinned against the image), the pins' answers, the
//! sites' bits.

/// Seconds a scan survives off target before X4 loses it (C: SCM_GRACE_SECONDS; X4's constant, pinned).
pub const GRACE_SECONDS: f64 = 2.0;
/// Deep-scan progress per second on target (C: SCM_RATE; X4's constant, pinned).
pub const RATE: f64 = 0.5;
/// The grace field's value while on target, as X4 writes it.
pub const GRACE_NONE: f64 = -1.0;
/// Below this the grace field counts as "on target" (C's `grace <= -0.9999`).
pub const GRACE_NONE_BELOW: f64 = -0.9999;
/// A pin answer: not checked yet.
pub const PIN_UNCHECKED: i32 = 0;
/// A pin answer: holds.
pub const PIN_HOLDS: i32 = 1;
/// A pin answer: failed.
pub const PIN_FAILED: i32 = -1;
/// scm_patched's bit: the abort tests' jump is ours.
pub const PATCHED_TESTS: i32 = 1;
/// scm_patched's bit: the progress body's jump is ours.
pub const PATCHED_BODY: i32 = 2;
/// The bytes a slot's text in the row stays below (C: 96).
pub const SLOT_TEXT_BYTES: usize = 96;
/// The capability table's "no such capability" index.
pub const CAPABILITY_NONE: u8 = u8::MAX;
/// The view cache's banks (an index at or past this reads no flags).
pub const VIEW_BANKS: u32 = 8;
