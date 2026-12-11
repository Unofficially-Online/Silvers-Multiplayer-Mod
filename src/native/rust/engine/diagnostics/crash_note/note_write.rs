//! The note file and the debug log: a line appended to each, the file opened per write so it works while the
//! process ends (C's crash_note_write).
use x4::guard::ExceptionInfo;
use x4::{Row, os};

use super::line_write;
use super::state::STATE;
use super::types::PATH_UNITS;

/// `text` appended to the note file and to the debug log, each opened per write; a path not set is skipped.
pub fn write(text: &[u8]) {
    for index in 0..2 {
        if STATE.path.at2(index, 0) == 0 {
            continue;
        }
        let mut path = [0u16; PATH_UNITS];
        for (unit, slot) in path.iter_mut().enumerate() {
            *slot = STATE.path.at2(index, unit);
        }
        let Some(mut file) = os::File::open_append(&path) else {
            continue;
        };
        let _ = file.write_some(text);
        let _ = file.flush();
    }
}

/// The line for `info` under `label`, built in `buffer` and written to the note unless it did not fit.
pub fn line(label: &str, info: &ExceptionInfo, buffer: &mut [u8]) {
    let mut row = Row::begin(buffer);
    line_write::text_as(label, info, &mut row);
    let length = usize::try_from(row.end()).unwrap_or(0);
    if length != 0 {
        write(&buffer[..length]);
    }
}
