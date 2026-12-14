//! Install the parameters observer only after the gate has prepared the original's unwind entry.
use x4::data::navigation_controller::proposed::function::UPDATE_ENGINE_PARAMETERS;
use x4::{gate, os};

use super::c_api;
use super::x4_needs::{UPDATE_TRAMPOLINE, update_matches};

/// Save the original word and retain its final byte, the start of X4's next instruction.
fn prepare() {
    let original = UPDATE_ENGINE_PARAMETERS.entry().load_plain::<[u8; 16]>();
    c_api::original_word().store_plain(original);
    let patch = c_api::patched_word();
    patch.store_plain(original);
    patch.store_plain([0xff_u8, 0x25, 0, 0, 0, 0]);
    patch.offset(6).store_plain(c_api::wrapper().value());
    patch.offset(14).store_plain(0x90_u8);
}

/// Publish installation only after the entry word was accepted.
pub fn install() -> bool {
    if gate::boot_mode() == 0
        || !os::cpu_has_cmpxchg16b()
        || !update_matches()
        || !UPDATE_TRAMPOLINE.ready()
        || !UPDATE_TRAMPOLINE.prepare_unwind()
    {
        return false;
    }
    prepare();
    if c_api::install_word() == 0 {
        return false;
    }
    c_api::set_installed(1);
    true
}

/// Record the actual result and keep the installed flag on a failed restore.
pub fn restore() {
    if c_api::installed() != 0 {
        c_api::set_restored(c_api::restore_word());
        if c_api::restored() != 0 {
            c_api::set_installed(0);
        }
    }
}
