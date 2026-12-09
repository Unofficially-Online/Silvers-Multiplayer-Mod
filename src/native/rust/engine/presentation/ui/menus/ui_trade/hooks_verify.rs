//! Whether the hooks are in: each entry still holds our jump to its stride.
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::{ENTRY_BYTES, HOOKS, STRIDE};

/// Hook `hook`'s part of the page: the copied prefix with its jump back, then the jump to the wrapper
/// (uitrade_stride).
pub fn stride(hook: u32) -> Address {
    STATE.page.get().offset((STRIDE * hook) as usize)
}

/// Hook `hook`'s entry in X4's code (the image, or a C test's stand-in).
pub fn entry_address(hook: u32) -> Address {
    x4::image::address_in(c_api::image_base(), c_api::hook_entry_rva(hook))
}

/// The entry of hook `hook` holds `bytes` (C's memcmp of the entry's first bytes).
pub fn entry_holds(hook: u32, bytes: &[u8]) -> bool {
    let mut here = [0u8; 16];
    c_api::read_code(entry_address(hook), &mut here[..bytes.len()]);
    here[..bytes.len()] == *bytes
}

/// True while every entry still holds our jump (uitrade_intact).
pub fn intact() -> bool {
    if STATE.installed.get() == 0 || STATE.page.get().is_null() {
        return false;
    }
    let patched = STATE.patched.get();
    (0..HOOKS).all(|hook| entry_holds(hook, &patched[hook as usize][..ENTRY_BYTES]))
}
