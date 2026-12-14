//! The rows of posted cutscenes: "tick= id= key=" in a ring of eight, drained by the Lua row method (C's cr_row,
//! cr_take_row).
use x4::data::{cutscene, std_string};
use x4::{Address, Row};

use super::state::STATE;
use super::types::*;

/// The cutscene's key as the row shows it: letters, digits and _ only, else empty (C's key[] in cr_row).
fn key_read(cutscene: Address) -> [u8; KEY_BYTES] {
    let mut key = [0u8; KEY_BYTES];
    let string = cutscene.offset(cutscene::KEY);
    // C's && chain: size, capacity, the bounds, the pointer of a long key, then the characters.
    if let Some(size) = string.offset(std_string::SIZE).read::<u64>()
        && let Some(capacity) = string.offset(std_string::CAPACITY).read::<u64>()
        && size != 0
        && size < KEY_BYTES as u64
        && let Some(at) = if capacity <= INLINE_CAPACITY { Some(string) } else { string.read::<Address>() }
        && at.read_into(&mut key[..size as usize])
    {
        key[size as usize] = 0;
    }
    let end = key.iter().position(|&byte| byte == 0).unwrap_or(KEY_BYTES);
    if !key[..end].iter().all(|&byte| byte.is_ascii_alphanumeric() || byte == b'_') {
        key[0] = 0;
    }
    key
}

/// One row for a posted cutscene (C's cr_row).
pub fn row_log(tick: u64, id: i32, cutscene: Address) {
    let key = key_read(cutscene);
    let end = key.iter().position(|&byte| byte == 0).unwrap_or(KEY_BYTES);
    let head = STATE.row_head.get();
    STATE.row_head.set(head.wrapping_add(1));
    STATE.rows.with_mut(|rows| {
        let mut row = Row::begin(&mut rows[(head % ROWS as u32) as usize]);
        row.append_text("tick=").append_u64(tick).append_text(" id=").append_int(id).append_text(" key=");
        row.append_chars(if end != 0 { &key[..end] } else { b"-" });
    });
    let head = STATE.row_head.get();
    if head.wrapping_sub(STATE.row_tail.get()) > ROWS as u32 {
        STATE.row_tail.set(head.wrapping_sub(ROWS as u32));
    }
}

/// The ring index of the next row not read, None when none (C's cr_take_row).
pub fn row_take() -> Option<usize> {
    let tail = STATE.row_tail.get();
    if tail == STATE.row_head.get() {
        return None;
    }
    STATE.row_tail.set(tail.wrapping_add(1));
    Some((tail % ROWS as u32) as usize)
}

/// Row `index` of the ring up to its terminator.
pub fn row_text(index: usize) -> ([u8; ROW_BYTES], usize) {
    let row = STATE.rows.at(index);
    let end = row.iter().position(|&byte| byte == 0).unwrap_or(ROW_BYTES);
    (row, end)
}
