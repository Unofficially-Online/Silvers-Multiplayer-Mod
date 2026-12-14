//! Function coverage's list: coverage.txt next to this DLL (image RVAs, one per line), read whole and handed
//! to C's parser (cov_load_text in diagnostics/census/coverage.h). The DLL's path is asked of C.
use x4::crt::CBlock;
use x4::os::File;

use super::c_api;
use super::types::COV_MAX;

/// Windows' MAX_PATH: the longest DLL path taken.
const MAX_PATH: usize = 260;
/// The list's name with its 0, as UTF-16 (C's L"coverage.txt").
const LIST_NAME: [u16; 13] = {
    let name = b"coverage.txt\0";
    let mut wide = [0u16; 13];
    let mut i = 0;
    while i < wide.len() {
        wide[i] = name[i] as u16;
        i += 1;
    }
    wide
};
/// The longest list read (C's char text[COV_MAX * 20]); a longer file is refused.
const LIST_BYTES: usize = COV_MAX as usize * 20;

/// C's cov_load: the list read and taken in full; false without the DLL's path, the file, all of its bytes
/// (a list past LIST_BYTES) or when the parser refused a line.
pub fn list_load() -> bool {
    let mut path = [0u16; MAX_PATH + 16];
    let mut n = c_api::own_module_path(&mut path[..MAX_PATH]);
    if n == 0 || n >= MAX_PATH {
        return false;
    }
    while n > 0 && path[n - 1] != u16::from(b'\\') && path[n - 1] != u16::from(b'/') {
        n -= 1;
    }
    path[n..n + LIST_NAME.len()].copy_from_slice(&LIST_NAME);
    let Some(mut file) = File::open_read(&path[..n + LIST_NAME.len()], false) else {
        return false;
    };
    let Some(text) = CBlock::<u8>::allocate(LIST_BYTES) else {
        return false;
    };
    let got = text.with_mut(|bytes| file.read_some(&mut bytes[..LIST_BYTES]));
    let sized = file.size();
    drop(file);
    let ok = match (got, sized) {
        (Some(got), Some(size)) if size == i64::from(got) => c_api::list_parse(text, got as usize),
        _ => false,
    };
    text.free();
    ok
}
