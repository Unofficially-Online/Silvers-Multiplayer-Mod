//! The precision argument of X4's number-to-text call that makes it write 17 significant digits.
use super::c_api::decade_c;

/// The precision for 17 significant digits of `v` (C's join_fmt_precision): 16 below 1, else 16 less the decade.
pub fn compute_precision(v: f64) -> u32 {
    let a = f64::from_bits(v.to_bits() & !(1u64 << 63)); // C's fabs
    if a < 1.0 {
        return 16;
    }
    let d = x4::float::to_i32_c(decade_c(a));
    if d >= 16 { 0 } else { 16i32.wrapping_sub(d) as u32 }
}
