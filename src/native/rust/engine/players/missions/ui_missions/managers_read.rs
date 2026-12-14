//! X4's mission and conversation managers, read only: the manager a global points to, a vector's entry count,
//! the conversation's state.
use x4::{Address, data, image};

use super::c_api;

/// The manager the image global at `rva` points to, NULL when unreadable (uimis_manager).
pub fn read_manager(rva: u32) -> Address {
    image::address_in(c_api::image_base(), rva).read::<Address>().unwrap_or(Address::NULL)
}

/// The number of entries of the vector (begin, end) at `manager` + `at`, -1 when unreadable or not a whole
/// number of `size`-byte entries (uimis_count; C's `long`).
pub fn read_count(manager: Address, at: usize, size: u32) -> i32 {
    let mut bounds = [0usize; 2];
    if manager.is_null() || !manager.offset(at).read_slice(&mut bounds) {
        return -1;
    }
    let [begin, end] = bounds;
    let size = size as usize;
    if end < begin || (end - begin) % size != 0 {
        return -1;
    }
    ((end - begin) / size) as i32
}

/// The conversation manager's state into `state` (-1 when unreadable) and whether it holds a conversation into
/// `current`; false when unreadable (uimis_conv_state).
pub fn read_conversation(state: &mut i32, current: &mut i32) -> bool {
    let manager = read_manager(data::conversation_manager::global::INSTANCE.rva);
    *state = -1;
    *current = 0;
    if manager.is_null() {
        return false;
    }
    match manager.offset(data::conversation_manager::STATE).read::<i32>() {
        Some(value) => *state = value,
        None => return false,
    }
    let Some(conversation) = manager.offset(data::conversation_manager::CURRENT).read::<usize>() else {
        return false;
    };
    *current = i32::from(conversation != 0);
    true
}
