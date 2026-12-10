//! The render walk's view cache of a component (sample.h's predict_view_block): the pose block of the bank the
//! MoveWorker published last, the other bank's block and the cached parent; guarded reads (slot 6 and slot 10).
use x4::data::{component, component_view_cache};
use x4::{Address, image};

/// One component's view-cache entry as read.
#[derive(Clone, Copy)]
pub struct ViewBlock {
    /// The pose block of the published bank.
    pub block: Address,
    /// The other bank's pose block.
    pub other: Address,
    /// The parent the published bank cached (its address as a number).
    pub parent: u64,
}

/// predict_view_block: `object`'s view-cache entry in the bank published last; None for NULL, an unreadable index,
/// an index past 1 or an unreadable word (C's reads in C's order).
pub fn block(object: Address) -> Option<ViewBlock> {
    if object.is_null() {
        return None;
    }
    let index = image::read_global::<u32>(&component::global::VIEW_CACHE_LATEST_INDEX).filter(|&i| i <= 1)?;
    let published = object.offset(component::VIEW_CACHE + index as usize * component::VIEW_CACHE_STRIDE);
    let other = object.offset(component::VIEW_CACHE + (1 - index) as usize * component::VIEW_CACHE_STRIDE);
    let cached = published.read::<Address>()?;
    let block = published.offset(component_view_cache::proposed::POSE_BLOCK).read::<Address>()?;
    let other = other.offset(component_view_cache::proposed::POSE_BLOCK).read::<Address>()?;
    Some(ViewBlock { block, other, parent: cached.value() as u64 })
}
