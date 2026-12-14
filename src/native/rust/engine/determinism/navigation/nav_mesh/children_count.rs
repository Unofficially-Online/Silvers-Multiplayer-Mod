//! Compare the view bank's child list with the live buckets used by the attention walk.
use x4::data::{child_table::proposed as buckets, component, vector};
use x4::{Address, image};

use super::x4_needs;

/// An unreadable bank selector leaves zero, the initial index.
pub fn cached(component: Address) -> u32 {
    let cell = image::address(component::global::VIEW_CACHE_INDEX.rva);
    let bank = cell.read::<u32>().unwrap_or(0);
    if bank >= 2 {
        return 0;
    }
    let view = component.offset(bank as usize * component::VIEW_CACHE_STRIDE);
    let Some(begin) = view.offset(component::proposed::VIEW_CHILDREN).read::<u64>() else {
        return 0;
    };
    let Some(end) = view.offset(component::CACHED_CHILDREN_END).read::<u64>() else {
        return 0;
    };
    (end.saturating_sub(begin) / size_of::<u64>() as u64) as u32
}

/// Reject a malformed structural range, allowing spans of exactly one MiB.
fn range(start: Address, end: Address) -> Option<core::ops::Range<usize>> {
    let begin = start.read::<usize>()?;
    let end = end.read::<usize>()?;
    (end >= begin && end - begin <= 0x100000).then_some(begin..end)
}

/// Missing child pointers and unreadable entries are skipped. Structural faults invalidate the count.
pub fn live(component: Address) -> Option<u32> {
    let mut count = 0u32;
    for offset in [component::ATTACHMENTS, component::CHILDREN] {
        let blocks = component.offset(offset).read::<Address>()?;
        if blocks.is_null() || x4_needs::child_count(blocks).read::<u32>()? == 0 {
            continue;
        }
        let list = range(blocks.offset(buckets::BUCKETS), x4_needs::buckets_end(blocks))?;
        for bucket in list.step_by(buckets::BUCKET_SIZE as usize) {
            let at = Address::new(bucket);
            for ptr in range(at, at.offset(vector::END))?.step_by(size_of::<u64>()) {
                if Address::new(ptr).read::<u64>().is_some_and(|id| id != 0) {
                    count = count.wrapping_add(1);
                }
            }
        }
    }
    Some(count)
}
