//! The test selectors keep the current build on failure. Gate verification remains separate.
use ::x4::state::CText;

use super::c_api;

/// Size of the test selector's bounded header read.
const HEADER_BYTES: usize = 1024;
/// Size of the fixed DOS header that ends with the PE header offset.
const DOS_BYTES: usize = 64;

/// First table index matching both size and timestamp.
pub fn build_of(size: u64, timestamp: u32) -> i32 {
    (0..c_api::count())
        .find(|&i| c_api::file_size(i) == size && c_api::timestamp(i) == timestamp)
        .map_or(-1, |i| i as i32)
}

/// Change the one C build index only for the first match.
fn select(matches: impl Fn(u32) -> bool) -> bool {
    if let Some(i) = (0..c_api::count()).find(|&i| matches(i)) {
        c_api::set_current(i);
        true
    } else {
        false
    }
}

/// Select a build by its PE timestamp.
pub fn by_timestamp(stamp: u32) -> bool {
    select(|i| c_api::timestamp(i) == stamp)
}

/// Select a build by its file size.
pub fn by_size(size: u64) -> bool {
    select(|i| c_api::file_size(i) == size)
}

/// Read the timestamp from a header after validating the signature and available length.
fn header_timestamp(head: &[u8]) -> Option<u32> {
    let dos = head.get(..DOS_BYTES)?;
    let pe = u32::from_le_bytes(dos[DOS_BYTES - 4..].try_into().ok()?);
    if pe.wrapping_add(12) as usize > head.len() {
        return None;
    }
    let pe = pe as usize;
    let coff = head.get(pe..pe + 12)?;
    if &coff[..4] != b"PE\0\0" {
        return None;
    }
    Some(u32::from_le_bytes(coff[8..12].try_into().ok()?))
}

/// Try the test's bounded file header only for a non-null path.
pub fn file(path: CText) -> bool {
    if path.is_null() {
        return false;
    }
    let mut head = [0; HEADER_BYTES];
    let got = c_api::header(path, &mut head);
    header_timestamp(&head[..got]).is_some_and(by_timestamp)
}
