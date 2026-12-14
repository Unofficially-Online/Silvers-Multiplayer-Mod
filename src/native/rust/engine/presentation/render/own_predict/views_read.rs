//! The published pose block of a component (X4's view cache, the bank just finished): its parent, the block's
//! address, the word that holds it and the block's first 16 floats (C's opred_view).
use x4::data::{component, component_view_cache};
use x4::{Address, image};

/// Where a component's published pose block is.
#[derive(Clone, Copy)]
pub struct View {
    /// The parent (the cached one, equal to the live one).
    pub parent: Address,
    /// The pose block.
    pub block: Address,
    /// The view cache word that holds the block (slot 10 swaps it).
    pub at: Address,
}

/// The published pose block of `object` with its first 16 floats in `pose` (partly written when the last read
/// fails, as C's read_local); None when a read fails, the bank is unknown or the cached parent is not the live one.
pub fn read(object: Address, pose: &mut [f32; 16]) -> Option<View> {
    if object.is_null() {
        return None;
    }
    let index = image::read_global::<u32>(&component::global::VIEW_CACHE_LATEST_INDEX)?;
    if index > 1 {
        return None;
    }
    let cache = object.offset(component::VIEW_CACHE + index as usize * component::VIEW_CACHE_STRIDE);
    let cached = cache.read::<Address>()?;
    let live = object.offset(component::PARENT.offset).read::<Address>()?;
    if cached.is_null() || cached != live {
        return None;
    }
    let at = cache.offset(component_view_cache::proposed::POSE_BLOCK);
    let block = at.read::<Address>()?;
    if block.is_null() || !block.read_slice(pose) {
        return None;
    }
    Some(View { parent: live, block, at })
}
