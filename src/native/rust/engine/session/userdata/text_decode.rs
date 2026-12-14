//! A hex text back to its bytes (udv_unhex).

/// One hex digit's value; 99 for anything else (lowercase only, as the encoder writes).
fn digit(c: u8) -> u32 {
    match c {
        b'0'..=b'9' => u32::from(c - b'0'),
        b'a'..=b'f' => u32::from(c - b'a') + 10,
        _ => 99,
    }
}

/// `hex` decoded into `out`, 0-ended: false for an odd length, no room, a bad digit or a 0 byte; bytes before a
/// bad pair stay written (udv_unhex).
pub fn unhex(hex: &[u8], out: &mut [u8]) -> bool {
    let n = hex.len();
    if !n.is_multiple_of(2) || n / 2 >= out.len() {
        return false;
    }
    for i in (0..n).step_by(2) {
        let mut v = 0u32;
        for j in 0..2 {
            v = v.wrapping_mul(16).wrapping_add(digit(hex[i + j]));
        }
        if v > 255 || v == 0 {
            return false;
        }
        out[i / 2] = v as u8;
    }
    out[n / 2] = 0;
    true
}
