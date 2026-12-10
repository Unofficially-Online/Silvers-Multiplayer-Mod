//! The rule every Lua status method ends with: a row that fits is kept, a cut one ends in " ...CUT"
//! (srow_done).
use x4::CText;

use super::cuts_count;
use super::types::MARK;

/// The length a method gives Lua for its row (0: nil); `out[0]` was 0 before the builder ran, `n` is the
/// builder's answer (srow_done).
pub fn done(name: CText, out: &mut [u8], n: i32) -> i32 {
    let capacity = out.len();
    if n > 0 && (n as usize) < capacity {
        return n;
    }
    if capacity < MARK.len() + 1 || out[0] == 0 {
        return 0;
    }
    out[capacity - 1] = 0;
    let mut have = out.iter().position(|&b| b == 0).unwrap_or(capacity - 1);
    if have != capacity - 1 && !(n > 0 && n as usize >= capacity) {
        return 0; // room left: not a size question
    }
    if have > capacity - MARK.len() {
        have = capacity - MARK.len();
    }
    out[have..have + MARK.len()].copy_from_slice(MARK);
    cuts_count::count(name);
    (have + MARK.len() - 1) as i32
}
