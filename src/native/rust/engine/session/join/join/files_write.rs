//! Files: a file written whole through "<path>.tmp" (private while open, flushed) that then replaces the path.
use x4::os::{self, File};

/// C's MAX_PATH + 8: the temporary path's buffer in units.
const TEMP_UNITS: usize = 260 + 8;

/// The ".tmp" suffix in UTF-16.
const TEMP_SUFFIX: [u16; 4] = [b'.' as u16, b't' as u16, b'm' as u16, b'p' as u16];

/// Our bound on one WriteFile (C's 1u << 30).
const WRITE_PIECE: usize = 1 << 30;

/// C's join_file_write: `data` into "<path>.tmp" (private) in pieces of at most 1 GiB, flushed (also after a failed
/// write), closed, moved over `path` (the wide path with its 0); false: path too long, a step failed, a write put 0.
pub fn file_write(path: &[u16], data: &[u8]) -> bool {
    let units = path.iter().position(|&u| u == 0).expect("join_file_write: a 0-terminated path");
    if units + 5 >= TEMP_UNITS {
        return false;
    }
    let mut temp = [0u16; TEMP_UNITS];
    temp[..units].copy_from_slice(&path[..units]);
    temp[units..units + TEMP_SUFFIX.len()].copy_from_slice(&TEMP_SUFFIX);
    let Some(mut file) = File::create_private(&temp) else {
        return false;
    };
    let mut at: usize = 0;
    let mut ok = true;
    while ok && at < data.len() {
        let piece = (data.len() - at).min(WRITE_PIECE);
        match file.write_some(&data[at..at + piece]) {
            Some(put) if put != 0 => at += put as usize,
            _ => ok = false,
        }
    }
    let flushed = file.flush();
    ok = flushed && ok;
    drop(file);
    ok && os::move_file_replacing(&temp, path)
}
