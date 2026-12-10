//! What the C unit sees of join precise while C code still reads it (tools/dev/rust_shell.py), and what it takes
//! from the C library: log10 and floor for the precision, the "%.16e" text of a double, atoi for its exponent.
//! The hooks, the redirect and the state stay C (join_precise/c_shared.h, c_kept_fmt.h, c_kept_parse.h).
use x4::c::*;

use super::types::{DIGITS_MAX, TEXT_BYTES};
use super::{digits_read, names_check, precisions_compute};

/// `floor(log10(a))` by the C library (the decade of a, 1 <= a).
pub fn decade_c(a: f64) -> f64 {
    decade_raw(a)
}

/// The "%.16e" text of `v` in `out`, ended by a NUL (C's snprintf into the 64-byte buffer): its count.
pub fn text_e16_c(out: &mut [u8; TEXT_BYTES], v: f64) -> i32 {
    text_e16_raw(out.as_mut_ptr(), v)
}

/// C's atoi of `text` (an exponent such as "+05" or "-308", ended by a NUL within `text`).
pub fn exponent_c(text: &[u8]) -> i32 {
    exponent_raw(text.as_ptr())
}

/// join_precise_digits for C: the digits into the caller's 32 bytes; `n` and `exp10` only for a plain decimal.
fn digits_c(s: *const c_char, digits: *mut c_char, n: *mut c_uint, exp10: *mut c_int) -> c_int {
    let text = cstr(s).expect("join_precise_digits: s");
    let out = slice_mut(digits.cast::<u8>(), DIGITS_MAX);
    let Some(decimal) = digits_read::read_digits(text, out) else {
        return 0;
    };
    put(n, decimal.count);
    put(exp10, decimal.exponent);
    1
}

/// join_precise_names for C: `n` digits of the caller's.
fn names_c(v: f64, digits: *const c_char, n: c_uint, exp10: c_int) -> c_int {
    let wanted = slice(digits.cast::<u8>(), (n as usize).min(DIGITS_MAX));
    flag(names_check::names_digits(v, wanted, n, exp10))
}

x4::c_api! {
    module "session/join/join_precise" prefix x4jpr;
    functions {
        fn join_fmt_precision(v: f64) -> c_uint = precisions_compute::compute_precision(v);
        fn join_precise_digits(s: *const c_char, digits: *mut c_char, n: *mut c_uint, exp10: *mut c_int) -> c_int =
            digits_c(s, digits, n, exp10);
        fn join_precise_names(v: f64, digits: *const c_char, n: c_uint, exp10: c_int) -> c_int =
            names_c(v, digits, n, exp10);
    }
    imports {
        fn decade_raw(a: f64) -> f64 = "floor(log10(a))";
        fn text_e16_raw(out: *mut u8, v: f64) -> c_int = "snprintf((char *)out, 64, \"%.16e\", v)";
        fn exponent_raw(text: *const u8) -> c_int = "atoi((const char *)text)";
    }
    c_includes {
        "session/join/join_precise/c_kept_fmt.h";
        "session/join/join_precise/c_kept_parse.h";
    }
}
