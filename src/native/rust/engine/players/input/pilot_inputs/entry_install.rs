//! Install the pilot route through the existing request trampoline and the shared entry owner.
use x4::{os, patch, thunk};

use super::c_api as c;
use super::x4_needs as game;

/// The first capture pin check, success or refusal, is cached for the session.
pub fn capture_pins() -> bool {
    if c::capture_checked.get() == 0 {
        c::capture_checked.set(if game::capture_matches() { 1 } else { -1 });
    }
    c::capture_checked.get() == 1
}

/// Only a suppressing window needs to pin the context handlers and authority predicate.
pub fn suppress_pins() -> bool {
    if c::suppress_checked.get() == 0 {
        c::suppress_checked.set(if game::suppression_matches() { 1 } else { -1 });
    }
    c::suppress_checked.get() == 1
}

/// Check the existing observer's pins and trampoline before publishing any entry word.
fn ready() -> bool {
    c::armed.get() != 0
        && c::running() != 0
        && c::request_enabled() == 0
        && c::has_thunk() != 0
        && os::thread_id() == c::ui_thread()
        && c::request_pins() != 0
        && game::registry_matches()
        && (c::suppress.get() == 0 || suppress_pins())
        && thunk::Slot::at(game::TRAMPOLINE).ready()
}

/// Route before swapping the entry, withdrawing the owner on a refused swap.
pub fn install() -> bool {
    if c::installed.get() != 0 {
        return true;
    }
    if !ready() {
        return false;
    }
    let Some(dispatch) = thunk::Slot::at(game::DISPATCH).code() else {
        return false;
    };
    let entry = game::request_entry();
    let distance = patch::rel32(entry, dispatch.address());
    if i32::try_from(distance).is_err() {
        return false;
    }
    c::original_word.set(entry.load_plain());
    c::patched_word.set(c::original_word.get());
    c::write_jump(patch::jump_bytes(distance));
    c::set_entry_owner(1);
    if c::swap_request(c::original_word.get(), c::patched_word.get()) == 0 {
        c::set_entry_owner(0);
        return false;
    }
    c::installed.set(1);
    c::restored.set(0);
    true
}

/// Ownership compares the whole eight-byte word, including its unmodified suffix.
pub fn owned() -> bool {
    c::installed.get() == 0 || game::request_entry().load_plain::<u64>() == c::patched_word.get()
}
