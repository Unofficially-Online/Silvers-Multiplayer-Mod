//! The start hook is a writable pointer. Change it only from the expected previous owner.
use x4::data::thread::global::START_HOOK_POINTER;
use x4::data::thread::proposed::function::{ENTRY_TRAMPOLINE, INIT_MAIN_FP, START_HOOK};
use x4::{Address, float, image, patch, pin_ok};

use super::{c_api, control_set, environment_arm, x4_needs};

/// Call X4's own start routine first, then fix this new thread's word unconditionally.
pub fn start() {
    let original = START_HOOK.as_c_fn::<extern "C" fn()>();
    original();
    float::set_mxcsr(control_set::fixed(float::mxcsr()));
    c_api::count_start();
}

/// Validate the hook, the thread entry and the main thread's FP initializer in order.
pub fn pins() -> bool {
    x4_needs::start_pinned() && pin_ok(&ENTRY_TRAMPOLINE) && pin_ok(&INIT_MAIN_FP)
}

/// Report zero for the original, one for our wrapper and minus one for unreadable or foreign.
pub fn state() -> i32 {
    let Some(current) = image::read_global::<Address>(&START_HOOK_POINTER) else {
        return -1;
    };
    if current == START_HOOK.entry() {
        0
    } else if current == c_api::hook() {
        1
    } else {
        -1
    }
}

/// Install while the other threads are suspended.
pub fn install() -> bool {
    let at = image::address(START_HOOK_POINTER.rva);
    patch::swap_entry_unprotected(at, START_HOOK.entry(), c_api::hook())
}

/// Return the pointer only if the wrapper still owns it.
pub fn restore() -> bool {
    let at = image::address(START_HOOK_POINTER.rva);
    patch::swap_entry_unprotected(at, c_api::hook(), START_HOOK.entry())
}

/// Observe mode never owns the start pointer.
pub fn owned() -> bool {
    c_api::INSTALLED.get() == 0 || c_api::MODE.get() != environment_arm::DEFAULT || state() == 1
}
