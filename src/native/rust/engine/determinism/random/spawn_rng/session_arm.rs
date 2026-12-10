//! The arming, the code check and the stop (C's spawn_rng_arm, spawn_rng_owned and spawn_rng_restore): Generate's
//! entry word swapped for a jump to the shared Generate wrapper's thunk slot before the load.
use x4::data::ship_generator;
use x4::{Address, Ordering, gate};

use super::c_api;
use super::state::STATE;
use super::types::{JMP_REL32, KEY, OBSERVE};

/// gate.spawn_rng(mode): true when armed; an armed module answers whether it runs in this mode. A loading-UI
/// reload that reruns the configuration with the same mode is accepted.
pub fn arm(mode: i32) -> bool {
    let mode = if mode == KEY { KEY } else { OBSERVE };
    if STATE.armed.get() != 0 {
        return gate::active() && STATE.installed.get() != 0 && STATE.mode.get() == mode;
    }
    if !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !c_api::thunk_present()
        || c_api::creation_started()
        || !c_api::pins()
        || !c_api::thunk_slot_ready()
    {
        return false;
    }
    if !patch_words() {
        return false;
    }
    STATE.mode.set(mode);
    if !c_api::swap(STATE.original_word.get(), STATE.patched_word.get()) {
        return false;
    }
    STATE.installed.set(1);
    STATE.armed.set(1);
    STATE.active.store(1, Ordering::SeqCst);
    true
}

/// Generate's entry (C's X4P(SPAWN_RNG_ENTRY)).
fn entry() -> Address {
    x4::image::address(ship_generator::function::GENERATE.rva)
}

/// The jump's reach from the entry's end to the thunk target checked, then X4's entry word and our patched word
/// (`e9 rel32` over its first five bytes, the other three X4's) kept; false out of rel32 reach.
fn patch_words() -> bool {
    let distance = (c_api::thunk_target().value() as i64).wrapping_sub(entry().offset(5).value() as i64);
    let Ok(rel) = i32::try_from(distance) else {
        return false;
    };
    let original = entry().load_plain::<u64>();
    let mut bytes = original.to_le_bytes();
    bytes[0] = JMP_REL32;
    bytes[1..5].copy_from_slice(&rel.to_le_bytes());
    STATE.original_word.set(original);
    STATE.patched_word.set(u64::from_le_bytes(bytes));
    true
}

/// Not installed, or Generate's entry still holds our word (the gate's code check).
pub fn owned() -> bool {
    STATE.installed.get() == 0
        || x4::image::address(ship_generator::function::GENERATE.rva).load_plain::<u64>()
            == STATE.patched_word.get()
}

/// At the stop: no new scopes, X4's entry word back.
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.active.store(0, Ordering::SeqCst);
    if STATE.installed.get() != 0 && c_api::swap(STATE.patched_word.get(), STATE.original_word.get()) {
        STATE.installed.set(0);
    }
    STATE.restored.set(i32::from(STATE.installed.get() == 0));
}
