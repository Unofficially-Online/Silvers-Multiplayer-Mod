//! The X4 code this module patches: our page and the ConnectTo stub here; the sites themselves (the 20 loads of
//! the universe record, SetAttention's slot-703 call, ConnectTo's SetAttention call), their pins (x4_require) and
//! their writes are the C library's patch sites (x4/patch.h), declared in rust.h as the C module's sites.h has them.
use core::ffi::c_void;

use x4::data::{component, universe};
use x4::{image, patch};

use crate::neighbours::*;

/// Our page: the call target pointer at 0, the universe pointer at 8, the shadow universe at 0x1000.
pub const VIEW_PAGE_CALL: usize = 0x0;
pub const VIEW_PAGE_UNIVERSE: usize = 0x8;
pub const VIEW_PAGE_SHADOW: usize = 0x1000;
pub const VIEW_SHADOW_SIZE: usize = x4::data::universe::STANDIN_SIZE as usize;
pub const VIEW_STUB_SIZE: usize = 0x1000;
/// `e8 <d32>`: call rel32.
const CALL_REL_LENGTH: u32 = 5;

pub const VIEW_UNIVERSE: u32 = universe::global::INSTANCE.rva;
pub const VIEW_CONNECT_CALL: u32 = component::site::CONNECT_TO_SET_ATTENTION_CALL.rva;

/// Each site's state (0 X4's bytes, 1 ours, -1 anything else), the pins, the page and the writes: the C library's
/// patch sites (rust.h).
pub fn site_state(i: usize) -> i32 {
    x4vp_c_site_state(i as u32)
}

pub fn call_state() -> i32 {
    x4vp_c_call_state()
}

pub fn connect_state() -> i32 {
    x4vp_c_connect_state()
}

/// ConnectTo's site holds our bytes (the status row's connect=).
pub fn connect_installed() -> i32 {
    x4vp_c_connect_installed()
}

pub fn pins() -> bool {
    x4vp_c_pins() != 0
}

pub fn page_near() -> *mut u8 {
    x4vp_c_page_near()
}

pub fn install_patches() -> bool {
    x4vp_c_install_patches() != 0
}

/// True when none is left patched.
pub fn remove_patches() -> bool {
    x4vp_c_remove_patches() != 0
}

/// The stub page: within reach of the site, executable, holding jmp [rip+0] to view_connect_attention.
pub fn stub_near() -> *mut u8 {
    patch::alloc_near(image::p(VIEW_CONNECT_CALL), VIEW_STUB_SIZE, |p| {
        patch::disp_fits(VIEW_CONNECT_CALL, CALL_REL_LENGTH, p)
            && patch::make_jump_stub(p, VIEW_STUB_SIZE, crate::exports::connect_attention_entry())
    })
}

/// The call target our page holds: view_attention's address.
pub fn page_entry() -> *const c_void {
    crate::exports::attention_entry()
}
