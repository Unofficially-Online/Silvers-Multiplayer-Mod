//! Keep the table order and stop at the first slot that cannot be emitted.
use ::x4::Address;

use super::super::thunk_page::{MAX_SLOT_BYTES, PAGE_BYTES};
use super::c_api;
use super::types::Recipe;

/// First recipe starting at this exact offset.
pub fn find(offset: u32) -> Option<&'static Recipe> {
    c_api::recipes().iter().find(|r| r.offset == offset)
}

/// Write the unpublished page, including the separate world wait entry last.
pub fn prepare(page: Address) -> bool {
    if page == Address::NULL {
        return false;
    }
    c_api::clear_page(page);
    let mut end = 0;
    for r in c_api::recipes() {
        let start = r.offset as usize;
        let size = r.size as usize;
        if start < end || start > PAGE_BYTES || size > PAGE_BYTES - start {
            return false;
        }
        if !c_api::emit(page.offset(start), r) {
            return false;
        }
        end = start + size;
    }
    c_api::finish_page(page);
    true
}

/// Compare the live slot only if the selected recipe emitted successfully.
pub fn ready(offset: u32) -> bool {
    let mut expected = [0; MAX_SLOT_BYTES];
    let Some(r) = find(offset) else {
        return false;
    };
    c_api::emit_expected(&mut expected, r) && c_api::matches(offset, &expected, r.size)
}
