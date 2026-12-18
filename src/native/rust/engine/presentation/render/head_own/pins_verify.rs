//! The pins: X4's head maker (its first 0x40 bytes), the head drop and the camera unlink with the two entries'
//! first bytes at arming; both entry jumps every tick; other modules' pins of the hooked functions seeing X4's bytes.
use core::ffi::c_int;

use x4::data::{camera, player_controller};
use x4::{Address, CText, image};

use super::c_api;
use super::state::STATE;
use super::types::{PATCH_BYTES, PIN_VIEW_BYTES};

/// X4's head maker's entry (HOWN_MAKE).
pub const MAKE_ENTRY: u32 = player_controller::proposed::site::MAKE_COCKPIT_HEAD_ENTRY_SITE.rva;
/// X4's head drop's entry (HOWN_DROP).
pub const DROP_ENTRY: u32 = player_controller::proposed::pin::REMOVE_HEAD_LINK.rva;

/// Whether the maker, the drop and the unlink are X4's pinned code with the entries' first bytes, in C's order.
pub fn pins(base: Address) -> bool {
    c_api::pin_holds_in(base, &player_controller::proposed::pin::MAKE_COCKPIT_HEAD_START)
        && image::bytes_are_in(base, MAKE_ENTRY, &c_api::make_head())
        && c_api::pin_holds_in(base, &player_controller::proposed::pin::REMOVE_HEAD_LINK)
        && image::bytes_are_in(base, DROP_ENTRY, &c_api::drop_head())
        && c_api::pin_holds_in(base, &camera::proposed::function::UNLINK_CONTROLLER)
}

/// Every gate tick: both entries still jump to us; false when lost (hown_intact, stop 263).
pub fn intact() -> bool {
    let base = c_api::image_base();
    !STATE.installed.is_set()
        || (image::bytes_are_in(base, MAKE_ENTRY, &STATE.make_patched.get())
            && image::bytes_are_in(base, DROP_ENTRY, &STATE.drop_patched.get())
            && super::camera_owner::intact(base)
            && super::speed_blur::intact(base)
            && super::teleport_view::intact(base))
}

/// Another module's pin of `size` bytes at `rva` of the image at `base`, seen with X4's five bytes in place of our
/// jump: Some(hash answer) for the maker or the drop while armed, None when not ours to answer (hown_pin_view).
pub fn pin_view(base: Address, rva: u32, size: u32, sha: CText) -> Option<c_int> {
    let head: [u8; PATCH_BYTES] = if rva == MAKE_ENTRY {
        c_api::make_head()
    } else if rva == DROP_ENTRY {
        c_api::drop_head()
    } else {
        return None;
    };
    if !STATE.installed.is_set()
        || base != c_api::image_base()
        || (size as usize) < PATCH_BYTES
        || size as usize > PIN_VIEW_BYTES
    {
        return None;
    }
    Some(c_api::hash_with_head(base, rva, size, sha, &head))
}
