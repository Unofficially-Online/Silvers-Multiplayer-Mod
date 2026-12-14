//! Aim the director's interpreter call at the AI observer for the duration of the session.
use x4::data::{ai_director, exec_state};
use x4::{gate, os, pin_ok};

use super::c_api;
use super::x4_needs::{AI_RUN, call_word, run_return, set_displacement};

/// Verify both pins and the thunk before saving either word.
fn displacement() -> Option<i32> {
    if gate::boot_mode() == 0
        || !os::cpu_has_cmpxchg16b()
        || !pin_ok(&ai_director::pin::MOVE_EXEC_STATE_RUN_CALL_REGION)
        || !pin_ok(&exec_state::function::RUN)
    {
        return None;
    }
    let stub = AI_RUN.code();
    if !AI_RUN.ready() {
        return None;
    }
    let distance = (stub?.address().value() as isize).wrapping_sub(run_return().value() as isize);
    i32::try_from(distance).ok()
}

/// Retain both words on a failed swap. Publish the exact seed argument only on success.
pub fn install(seed: i32) -> bool {
    let Some(relative) = displacement() else {
        return false;
    };
    let original = call_word().load_plain::<[u8; 16]>();
    c_api::original_word().store_plain(original);
    let patched = c_api::patched_word();
    patched.store_plain(original);
    set_displacement(patched, relative);
    if c_api::swap_in() == 0 {
        return false;
    }
    c_api::set_seeded(seed);
    c_api::set_installed(1);
    c_api::mark_verified();
    true
}

/// A failed restore leaves the flag set so the gate can report it.
pub fn restore() {
    if c_api::installed() != 0 {
        c_api::set_restored(c_api::swap_back());
        if c_api::restored() != 0 {
            c_api::set_installed(0);
        }
    }
}
