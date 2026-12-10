//! An empty batch of X4's: no member, its cursor at its sentinel, the sentinel linked to itself (C:
//! wlay_batch_empty). Guarded reads, in C's order.
use x4::Address;
use x4::data::pathing_batch::RESUME_NODE;
use x4::data::pathing_batch::proposed::{MEMBER_COUNT, SENTINEL};

/// Whether the batch at `batch` is readable and empty.
pub fn batch_empty(batch: Address) -> bool {
    let (Some(count), Some(sentinel), Some(cursor)) = (
        batch.offset(MEMBER_COUNT).read::<u64>(),
        batch.offset(SENTINEL).read::<usize>(),
        batch.offset(RESUME_NODE).read::<usize>(),
    ) else {
        return false;
    };
    if count != 0 || sentinel == 0 || cursor != sentinel {
        return false;
    }
    match Address::new(sentinel).read::<[usize; 2]>() {
        Some(links) => links[0] == sentinel && links[1] == sentinel,
        None => false,
    }
}
