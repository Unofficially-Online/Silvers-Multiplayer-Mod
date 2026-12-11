//! The shift byte's values and X4's divisor (C's gravidar_turn.h; the site is a fact).

/// X4's bytes at the site: shr rsi,3 (C's gturn_expect, kept in C's types.h for the tests).
pub const SHIFT_ORIGINAL: [u8; 4] = [0x48, 0xc1, 0xee, 0x03];
/// The shift's immediate byte, the last of the instruction (C's GTURN_SHIFT + 3).
pub const IMMEDIATE_AT: usize = 3;
/// X4's shift: count / 10 sectors a pass.
pub const SHIFT_X4: u8 = 3;
/// Our shift for a 20th of the sectors a pass.
pub const SHIFT_TWENTIETH: u8 = 4;
/// Our shift for a 40th of the sectors a pass.
pub const SHIFT_FORTIETH: u8 = 5;
/// X4's divisor of a pass (the round robin's model without this turn).
pub const DIVISOR_X4: u32 = 10;
/// The divisor of a 20th.
pub const DIVISOR_TWENTIETH: u32 = 20;
/// The divisor of a 40th.
pub const DIVISOR_FORTIETH: u32 = 40;
/// The longest measurement period gate.gravidar_turn takes, in ticks.
pub const EVERY_MAX: f64 = 100_000.0;
