//! Decimal digits of a whole number, as C's "%llu" and "%lld" print them.

/// The digits of `value` at the end of `out`: their start in `out` (C's "%llu").
pub fn write_u64(value: u64, out: &mut [u8; 20]) -> usize {
    let mut at = out.len();
    let mut rest = value;
    loop {
        at -= 1;
        out[at] = b'0' + (rest % 10) as u8;
        rest /= 10;
        if rest == 0 {
            return at;
        }
    }
}

/// `value` as C's "%lld" prints it into `out`: the length written.
pub fn write_i64(value: i64, out: &mut [u8; 21]) -> usize {
    let mut digits = [0u8; 20];
    let start = write_u64(value.unsigned_abs(), &mut digits);
    let mut n = 0;
    if value < 0 {
        out[0] = b'-';
        n = 1;
    }
    let length = digits.len() - start;
    out[n..n + length].copy_from_slice(&digits[start..]);
    n + length
}
