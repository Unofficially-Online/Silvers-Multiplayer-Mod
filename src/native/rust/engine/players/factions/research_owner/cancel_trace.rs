//! Diagnostic snapshots at the production cancellation call. No effect on library exchanges or receipts.
use x4::{Address, Ordering, Row, gate, image, os};

use super::c_api;
use super::state::STATE;
use super::types::{CANCEL_FRAMES, CANCEL_GETTER, CANCEL_KEEP, CancelRecord, IMAGE_LIMIT};

/// Identify the event by its type getter. Unknown and unreadable events pass through unobserved.
pub fn cancelled(event: Address) -> bool {
    if event.is_null() {
        return false;
    }
    let Some(vt) = event.read::<Address>() else { return false };
    !vt.is_null() && vt.offset(size_of::<usize>()).read::<Address>() == Some(image::address(CANCEL_GETTER))
}

/// Use the current image coordinates, without translating to the reference build.
fn frame_offsets(base: usize, frames: impl Iterator<Item = usize>) -> [u32; CANCEL_FRAMES] {
    let mut result = [0; CANCEL_FRAMES];
    let offsets = frames.map(|at| at.wrapping_sub(base)).filter(|n| (1..IMAGE_LIMIT).contains(n));
    for (out, offset) in result.iter_mut().zip(offsets) {
        *out = offset as u32;
    }
    result
}

/// Snapshot the scopes and a bounded stack before the owner is consumed (rsch_cancel_note).
#[inline(never)]
pub fn note() {
    let index = STATE.cancels.load(Ordering::SeqCst) as usize % CANCEL_KEEP;
    let mut record = CancelRecord {
        tick: gate::tick(),
        scope: c_api::stock_scope_slot(),
        open: STATE.open.get(),
        pending: STATE.pending.get(),
        thread: if gate::on_frame_thread() { b'u' } else { b'o' },
        frames: [0; CANCEL_FRAMES],
    };
    let mut frames = [core::ptr::null_mut(); CANCEL_FRAMES + 6];
    let got = os::capture_rtl(0, &mut frames);
    record.frames = frame_offsets(image::base() as usize, frames[..got].iter().map(|&at| at as usize));
    STATE.cancel_recs.set_at(index, record);
    STATE.cancels.fetch_add(1, Ordering::SeqCst);
}

/// Oldest to newest, with only nonzero return addresses in each record.
pub fn status(row: &mut Row<'_>) {
    let count = STATE.cancels.load(Ordering::SeqCst);
    row.i64("cancels", count);
    let first = (count - CANCEL_KEEP as i64).max(0);
    for i in first..count {
        let record = STATE.cancel_recs.at(i as usize % CANCEL_KEEP);
        row.append_text(if i == first { " [" } else { ";" }).append_u64(record.tick);
        row.append_text("/s").append_uint(record.scope);
        row.append_text("/o").append_uint(record.open);
        row.append_text("/p").append_uint(record.pending);
        row.append_char(b'/').append_char(record.thread).append_char(b'/');
        for (j, offset) in record.frames.into_iter().take_while(|&n| n != 0).enumerate() {
            if j != 0 {
                row.append_char(b',');
            }
            row.append_hex(offset);
        }
    }
    if count != 0 {
        row.append_char(b']');
    }
}

/// Bounds and ordering of the stack portion of a cancellation record.
#[cfg(test)]
mod tests {
    use super::*;

    /// Ignore foreign frames, the base itself and the upper bound. Preserve order and truncate at eight.
    #[test]
    fn only_in_image_offsets_are_kept() {
        let frames = [99, 100, 123, 100 + IMAGE_LIMIT, 103];
        assert_eq!(frame_offsets(100, frames.into_iter()), [23, 3, 0, 0, 0, 0, 0, 0]);
        assert_eq!(frame_offsets(100, 101..111), [1, 2, 3, 4, 5, 6, 7, 8]);
    }
}
