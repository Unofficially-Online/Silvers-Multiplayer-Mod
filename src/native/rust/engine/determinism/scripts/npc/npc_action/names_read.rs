//! Cue names and the cue-name layout pins: an execution's static cue path through md/cue_name.h with the guarded
//! reader, the path fields' writers (CUE_PATH_PINS) and X4's own name getter with the code it calls (C's
//! npc_cue_name_ex, npc_cue_name, cue_path_pinned, npc_layout_pinned).
use core::ffi::c_char;

use x4::c::Opaque;
use x4::{image, mem};

use super::c_api;
use super::types::LAYOUT_PINS;

/// The cue path of `exec` into C's `char out[256]`: 0 unreadable, 1 named, 2 outside the NPC use cases when
/// `npc_only` (C's npc_cue_name_ex).
pub fn cue_name_ex(exec: Opaque, out: *mut c_char, npc_only: i32) -> i32 {
    c_api::cue_name_with(exec, out, npc_only)
}

/// The cue path of `exec`, NPC use cases only (C's npc_cue_name).
pub fn cue_name(exec: Opaque, out: *mut c_char) -> i32 {
    cue_name_ex(exec, out, 1)
}

/// The code that writes a static cue's path fields holds (md/cue_name.h's CUE_PATH_PINS, in order; C's
/// cue_path_pinned).
pub fn cue_path_pinned() -> bool {
    (0..c_api::cue_pin_count()).all(|index| {
        let at = image::address(c_api::cue_pin_rva(index)).as_c();
        mem::hash_ok_c(mem::image_slice(at, c_api::cue_pin_size(index) as usize), c_api::cue_pin_sha(index))
    })
}

/// The cue-name layout: the path fields, then X4's name getter, the code it calls and the formatters (C's
/// npc_layout_pinned).
pub fn layout_pinned() -> bool {
    cue_path_pinned()
        && LAYOUT_PINS.iter().all(|&(rva, size, sha)| mem::hash_ok_at(image::address(rva).as_c(), size, sha))
}
