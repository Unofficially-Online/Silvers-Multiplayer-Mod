//! Enumerate the walker's existing private regions and label the registration covering each byte.
use ::x4::Row;

use super::{c_api, registration, status_write};

/// Limit of the C region array.
pub const REGIONS: u32 = 512;
/// Larger regions do not belong to the stub page audit.
pub const LARGEST: usize = 0x100000;
/// One row of the existing hex dump.
const WIDTH: usize = 256;
/// Committed Windows region.
pub const COMMIT: u32 = 0x1000;
/// Region private to the process.
pub const PRIVATE: u32 = 0x20000;
/// Executable protections, ignoring modifier bits.
pub const EXECUTE: u32 = 0x10;
/// Executable and readable.
pub const EXECUTE_READ: u32 = 0x20;
/// Executable, readable and writable.
pub const EXECUTE_READ_WRITE: u32 = 0x40;
/// Executable with copy on write.
pub const EXECUTE_WRITE_COPY: u32 = 0x80;

/// Fields returned by one Windows query.
#[derive(Default)]
pub struct Region {
    /// First byte.
    pub base: usize,
    /// Size in bytes.
    pub size: usize,
    /// Allocation state.
    pub state: u32,
    /// Allocation type.
    pub kind: u32,
    /// Current protection including modifier flags.
    pub protect: u32,
}

/// Visit regions in increasing address order until the first failed or non-advancing query.
pub fn scan() -> i32 {
    c_api::reset_regions();
    let mut at = 0x10000usize;
    while at < 0x7ffffffe0000 {
        let Some(region) = c_api::region(at) else {
            break;
        };
        if region.state == COMMIT
            && region.kind == PRIVATE
            && matches!(
                region.protect & 255,
                EXECUTE | EXECUTE_READ | EXECUTE_READ_WRITE | EXECUTE_WRITE_COPY
            )
            && region.size <= LARGEST
            && c_api::region_count() < REGIONS
        {
            c_api::save_region(c_api::region_count(), region.base, region.size, region.protect);
        }
        let next = region.base.wrapping_add(region.size);
        if next <= at {
            break;
        }
        at = next;
    }
    c_api::region_count() as i32
}

/// A dot for no registration, plus for a foreign one, or the entry's base-36 digit.
fn cover(at: usize) -> u8 {
    let mut base = 0;
    let function = c_api::windows_lookup(at as u64, &mut base);
    if function.is_null() {
        return b'.';
    }
    registration::index(function as usize).map_or(b'+', |i| b"0123456789abcdefghijklmnopqrstuvwxyz"[i % 36])
}

/// Snapshot the bytes before checking their coverage, even when the destination will truncate.
pub fn row(index: u32, row: &mut Row<'_>) {
    let mut r = 0;
    let mut at = index as usize * WIDTH;
    while r < c_api::region_count() && at >= c_api::region_size(r) {
        at -= c_api::region_size(r);
        r += 1;
    }
    if r >= c_api::region_count() {
        return;
    }
    let base = c_api::region_base(r);
    let size = c_api::region_size(r);
    let n = size.wrapping_sub(at).min(WIDTH);
    let mut bytes = [0; WIDTH];
    let mut labels = [0; WIDTH];
    let start = base.wrapping_add(at);
    if c_api::read(start, &mut bytes[..n]).is_none() {
        bytes.fill(0);
    }
    for (k, label) in labels[..n].iter_mut().enumerate() {
        *label = cover(start.wrapping_add(k));
    }
    let image = c_api::image();
    let delta = if image != 0 { base.wrapping_sub(image) as i64 } else { 0 };
    row.uint("region", r).key("base");
    status_write::relative(row, delta);
    status_write::hex(row, "size", size as u64);
    status_write::hex(row, "protect", u64::from(c_api::region_protect(r)));
    status_write::hex(row, "at", at as u64);
    row.key("bytes");
    for &byte in &bytes[..n] {
        if !row.has_room(3) {
            break;
        }
        row.append_hex_digits(u32::from(byte), 2);
    }
    if row.fits() {
        row.chars("cover", &labels[..n]);
    }
}
