//! Putting our wrapper into NavigationController's vtable entry of its per-frame update (C's nav_install,
//! nav_swap).
use x4::data::navigation_controller;
use x4::patch::{self, PAGE_READWRITE};
use x4::{Address, gate, image, os, require};

use super::c_api;
use super::state::STATE;

/// The DLL of the old fixed-tick mod, whose own swap of this entry ours must not race (C's L"x4lan_fixedtick_64.dll").
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// The vtable entry of NavigationController's per-frame update.
fn entry() -> Address {
    image::address(navigation_controller::proposed::site::VTABLE_UPDATE.rva)
}

/// The entry made writable, `value` in place of `expected` when it still holds it, its protection put back
/// (that answer ignored, as C's): true when it held `expected` (C's nav_swap).
pub fn entry_swap(expected: Address, value: Address) -> bool {
    let Some(old) = patch::protect_code(entry(), 8, PAGE_READWRITE) else {
        return false;
    };
    let actual = entry().compare_exchange_u64(expected.value() as u64, value.value() as u64);
    let _ = patch::protect_code(entry(), 8, old);
    actual == expected.value() as u64
}

/// Install on a booted session without the old fixed-tick DLL, when X4's update still starts with the pinned
/// bytes and the entry still holds it: then the two switches are kept (C's nav_install).
pub fn install(seed: i32, initial_refresh: i32) -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded(&FIXED_TICK_DLL)
        || !require::pin_ok(&navigation_controller::proposed::pin::UPDATE_HEAD)
    {
        return false;
    }
    let x4_update = navigation_controller::proposed::function::UPDATE.entry();
    if !entry_swap(x4_update, c_api::hook_code()) {
        return false;
    }
    STATE.seeded.set(seed);
    STATE.initial_refresh.set(initial_refresh);
    STATE.installed.set(1);
    true
}
