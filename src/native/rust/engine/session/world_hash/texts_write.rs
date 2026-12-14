//! The census's text arrays (C: `char world_hash_summary[768]`, `char world_hash_state[384]`), written as snprintf
//! writes them: the text cut at the end, 0 ended, the bytes after the 0 left as they were.
use x4::Cell;
use x4::Row;
use x4::c::c_char;

/// The array's bytes (C's `char` read as unsigned).
pub fn text_bytes<const N: usize>(cell: &Cell<[c_char; N]>) -> [u8; N] {
    cell.load().map(|c| c as u8)
}

/// Write a row into the array in place: the row starts at its first byte.
pub fn text_write<const N: usize>(cell: &Cell<[c_char; N]>, body: impl FnOnce(&mut Row<'_>)) {
    let mut bytes = text_bytes(cell);
    {
        let mut row = Row::begin(&mut bytes);
        body(&mut row);
    }
    cell.store(bytes.map(|b| b as c_char));
}
