//! The CODE_PROTECT_STOP counters and the first recorded page and caller pairs.
use ::x4::Row;

use super::c_api;
use super::pages_track::KEPT;

/// Output bytes for the module name and offset of a page or caller.
const WHERE_BYTES: usize = 96;
/// Windows' ANSI file name buffer length.
pub const PATH_BYTES: usize = 260;

/// Module basename and relative hex offset, or the original address when the lookup failed.
fn location(address: usize) -> [u8; WHERE_BYTES] {
    let mut out = [0; WHERE_BYTES];
    let mut path = [0; PATH_BYTES];
    let mut row = Row::begin(&mut out);
    if let Some((base, n)) = c_api::module(address, &mut path) {
        let mut name = if n != 0 && n < PATH_BYTES { &path[..] } else { b"?" };
        for (i, &byte) in path.iter().take(n).enumerate() {
            if matches!(byte, b'/' | b'\\') {
                name = &path[i + 1..];
            }
        }
        row.append_chars(name).append_text("+").append_hex_u64(address.wrapping_sub(base) as u64);
    } else {
        row.append_hex_u64(address as u64);
    }
    row.finish();
    out
}

/// Snapshot the page table under the lock. Read the interlocked counters only after releasing it.
pub fn status(row: &mut Row<'_>) {
    c_api::enter();
    let open = c_api::count();
    let maximum = c_api::maximum();
    let mut held = 0u32;
    for i in 0..open {
        held = held.wrapping_add(c_api::writers(i));
    }
    let (pages, callers) = c_api::raised_locations();
    c_api::leave();

    let raised = c_api::raised();
    row.append_text("calls=").append_i64(c_api::calls());
    row.append_text(" passed=").append_i64(c_api::passes());
    row.append_text(" opened=").append_i64(c_api::opens());
    row.append_text(" joined=").append_i64(c_api::joins());
    row.append_text(" left=").append_i64(c_api::leaves());
    row.append_text(" closed=").append_i64(c_api::closes());
    row.append_text(" open=").append_uint(open);
    row.append_text(" held=").append_uint(held);
    row.append_text(" max_writers=").append_uint(maximum);
    row.append_text(" raised=").append_i64(raised);
    row.append_text(" untracked=").append_i64(c_api::untracked_count());
    row.append_text(" failed=").append_i64(c_api::failures());
    row.append_text(" first_raised=");
    if !row.fits() {
        return;
    }
    if raised == 0 {
        row.append_text("-");
        return;
    }
    for i in 0..KEPT {
        if i as i64 >= raised {
            break;
        }
        let page = location(pages[i]);
        let caller = location(callers[i]);
        if i != 0 {
            row.append_text(",");
        }
        row.append_chars(&page).append_text("@").append_chars(&caller);
        if !row.fits() {
            break;
        }
    }
}
