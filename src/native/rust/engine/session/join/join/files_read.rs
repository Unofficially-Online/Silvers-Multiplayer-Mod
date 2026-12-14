//! Files: UTF-8 paths from Lua made wide, and a whole file read into one C-heap block (the package, the save).
use x4::crt::CBlock;
use x4::os::{self, File};

/// Our bound on a file read whole (C's (LONGLONG)1 << 31).
const READ_MAX: i64 = 1 << 31;

/// C's join_wide: `utf8` as a 0-terminated wide path in `out` (its room: `out.len()` units); false when it is not
/// UTF-8 or does not fit with room to spare (C's MultiByteToWideChar answer n, the 0 counted: 0 < n < capacity).
pub fn wide(utf8: Option<&[u8]>, out: &mut [u16]) -> bool {
    let Some(text) = utf8 else {
        return false;
    };
    let capacity = out.len();
    os::utf8_to_utf16(text, out).is_some_and(|units| units < capacity)
}

/// C's join_file_read: the file at `path` (0-terminated) read whole into a C-heap block (C frees it) and its length;
/// None: not opened, size unknown, 0 or over 2 GiB, the heap refused, or a read failed or read nothing.
pub fn file_read(path: &[u16]) -> Option<(CBlock<u8>, usize)> {
    let mut file = File::open_read(path, false)?;
    let size = file.size().filter(|&s| s > 0 && s <= READ_MAX)?;
    let size = usize::try_from(size).ok()?;
    let block = CBlock::<u8>::allocate(size);
    let mut at: usize = 0;
    let mut ok = block.is_some();
    while ok && at < size {
        let got = block.and_then(|b| b.with_mut(|all| file.read_some(&mut all[at..size])));
        match got {
            Some(got) if got != 0 => at += got as usize,
            _ => ok = false,
        }
    }
    drop(file);
    if !ok {
        if let Some(b) = block {
            b.free();
        }
        return None;
    }
    block.map(|b| (b, at))
}
