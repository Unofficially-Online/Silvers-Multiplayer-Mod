//! Our wrapper into GameRender's vtable entry of its Move (VBI slot 10) and X4's back (C's render_rng_swap,
//! render_rng_restore).
use core::ffi::c_int;

use x4::data::game_render;
use x4::{Address, Ordering, image, patch};

use super::c_api;
use super::renders_set::x4_move;
use super::state::STATE;

/// GameRender's vtable entry of its Move (X4::GameRender vtable slot 1).
pub fn entry() -> Address {
    image::address(game_render::proposed::site::VTABLE_MOVE_SITE.rva)
}

/// The entry made writable, `value` in place of `expected` when it still holds it, its protection put back: true
/// when it held `expected` (C's render_rng_swap).
pub fn swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(entry(), expected, value)
}

/// At the stop (main thread): disarmed, then X4's Move back when the entry still holds ours (a foreign value stays).
pub fn restore() {
    STATE.active.swap(0, Ordering::SeqCst);
    if STATE.installed.get() == 0 {
        return;
    }
    STATE.restored.set(c_int::from(swap(c_api::move_wrapped_code(), x4_move())));
    if STATE.restored.get() != 0 {
        STATE.installed.set(0);
    }
}
