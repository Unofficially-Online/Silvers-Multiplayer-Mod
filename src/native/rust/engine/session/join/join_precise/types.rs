//! Join precise's sizes.

/// Significant digits a decimal text keeps (C's `char digits[32]`, `k < 32u`).
pub const DIGITS_MAX: usize = 32;

/// The exponent's largest magnitude a text may write; a longer one is not a plain decimal (C's `x > 100000`).
pub const EXPONENT_MAX: i32 = 100_000;

/// The buffer the "%.16e" text of a double is written into (C's `char b[64]`).
pub const TEXT_BYTES: usize = 64;
