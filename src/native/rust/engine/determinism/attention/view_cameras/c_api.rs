//! What the C unit sees of view cameras while C code still reads it (view points' C, gate.c, the tests), and what
//! the module asks of its C neighbours: view points' page, lock and chain refresh, the gate's session state, and
//! the kept C walk that finds a shot in the frame of its site (view_cameras/c_kept.h).
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::c::*;
use x4::data::{
    camera_animated, cutscene_manager, overlay_camera, shot_camera, stub, universe_id, universe_id_map,
};
use x4::{Address, CText};

use super::state::STATE;
use super::types::*;
use super::{cameras_latch, lua_export, module_arm, pins_check, shots_note, status_write};

/// C's VCAM_MAX by its C name (an array length).
const VCAM_MAX: usize = MAX;
/// The stand-in universe record on the view page (view points' VIEW_PAGE_SHADOW).
pub const PAGE_SHADOW: usize = 0x1000;
/// A std::list node's value (node[2]: the cutscene) in the cutscene manager's lists.
pub const LIST_NODE_VALUE: usize = 0x10;
/// The camera record's second anchor word, written with the anchor (unproven fact: card "Facts").
pub const RECORD_ANCHOR_SECOND: usize = 0x778;
/// The shot's end: SetAttention(target, 1), the shot in rbx (C's VCAM_SITE_END).
pub const SITE_END: u32 = shot_camera::proposed::site::RELEASE_SET_ATTENTION_RETURN.rva;
/// A camera shot's update after it made its camera, the shot in r14 (C's VCAM_SITE_SHOT).
pub const SITE_SHOT: u32 = shot_camera::proposed::site::UPDATE_SET_ATTENTION_RETURN.rva;
/// CameraAnimated's update after it made its camera, the shot in r14 (C's VCAM_SITE_ANIMATED).
pub const SITE_ANIMATED: u32 = camera_animated::proposed::site::UPDATE_SET_ATTENTION_RETURN.rva;

/// X4's registry lookup find(map, id, 4) (C's vcam_find_fn).
pub type FindFn = extern "C" fn(*mut c_void, u64, c_int) -> *mut c_void;
/// A test's stand-in for the frame walk: the shot at a site (C's vcam_frame_override).
pub type FrameFn = extern "C" fn(u32, c_int) -> *mut c_void;

x4::c_api! {
    module "determinism/attention/view_cameras" prefix x4vcam;
    state {
        vcams: [Shot; VCAM_MAX] = STATE.shots;
        vcam_armed: c_int = STATE.armed;
        vcam_pins_checked: c_int = STATE.pins_checked;
        vcam_animated: c_int = STATE.animated;
        vcam_animated_notes: u64 = STATE.animated_notes;
        vcam_shown: c_uint = STATE.shown;
        vcam_shown_ids: [u64; VCAM_MAX] = STATE.shown_ids;
        vcam_adds: u64 = STATE.adds;
        vcam_ends: u64 = STATE.ends;
        vcam_dropped: u64 = STATE.dropped;
        vcam_local: u64 = STATE.local;
        vcam_other: u64 = STATE.other;
        vcam_full: u64 = STATE.full;
        vcam_no_shot: u64 = STATE.no_shot;
        vcam_gone: u64 = STATE.gone;
        vcam_chains: u64 = STATE.chains;
        vcam_peak: u64 = STATE.peak;
        vcam_at_camera: u64 = STATE.at_camera;
        vcam_at_target: u64 = STATE.at_target;
        vcam_why: CText = STATE.why;
        vcam_base: Address = STATE.base;
        vcam_find: Option<extern "C" fn(*mut c_void, u64, c_int) -> *mut c_void> = STATE.find;
        vcam_frame_override: Option<extern "C" fn(u32, c_int) -> *mut c_void> = STATE.frame_override;
    }
    functions {
        fn vcam_pins() -> c_int = flag(pins_check::pins_check());
        fn vcam_note(site: u32) = shots_note::shot_note(site);
        fn vcam_record(i: c_uint) -> *mut u8 = cameras_latch::record_of(i).as_c();
        fn vcam_anchors() = cameras_latch::anchors_place();
        fn vcam_latch() = cameras_latch::cameras_latch();
        fn vcam_arm() -> c_int = module_arm::module_arm();
        fn vcam_animated_arm() -> c_int = module_arm::animated_arm();
        fn vcam_stop() = module_arm::module_stop();
        fn vcam_status(out: *mut c_char, capacity: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, capacity);
            status_write::status_write(&mut row)
        };
    }
    lua {
        lua_view_cameras = lua_export::view_cameras;
        lua_view_cameras_animated = lua_export::view_cameras_animated;
        lua_view_cameras_status = lua_export::view_cameras_status;
    }
    imports {
        fn session_active() -> c_int = "stats.active != 0";
        fn issued_tick() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn accept_ui() -> c_int = "accept_ui()";
        fn view_points_ready() -> c_int = "view_mode == VIEW_PLAYERS && view_installed && view_page";
        fn view_page() -> *mut u8 = "view_page";
        fn view_lock_ready() -> c_int = "view_lock_ready";
        fn view_lock_c() -> *mut c_void = "(void *)&view_lock";
        fn frame_register(site: u32, r14: c_int) -> *mut c_void = "vcam_frame_register(site, r14)";
        fn chain_refresh(anchor: *mut c_void) = "view_refresh_chain(x4_component_from_pointer(anchor))";
        fn status_done_c(name: CText, out: *mut c_char, capacity: usize, answer: c_int) -> c_int =
            "srow_done(name, out, capacity, answer)";
    }
    constants {
        VCAM_MAX = MAX;
        VCAM_PAGE = PAGE;
        VCAM_SIZE = SIZE;
        VCAM_LIST_MAX = LIST_MAX;
        VCAM_VTABLE = overlay_camera::global::VTABLE.rva;
        VCAM_SLOT1 = stub::rva::RETURN_TRUE;
        VCAM_MANAGER = cutscene_manager::global::INSTANCE.rva;
        VCAM_MAP = universe_id::global::MAP.rva;
        VCAM_FIND = universe_id_map::function::FIND.rva;
        VCAM_SITE_END = SITE_END;
        VCAM_SITE_SHOT = SITE_SHOT;
        VCAM_SITE_ANIMATED = SITE_ANIMATED;
        VCAM_ANIMATED_FN = camera_animated::proposed::function::UPDATE.rva;
        VCAM_ANIMATED_SIZE = camera_animated::proposed::function::UPDATE.size;
        VIEW_PAGE_SHADOW = PAGE_SHADOW;
        X4_OFF_CAMERA_ACTIVE = x4::data::camera::ACTIVE;
    }
    layouts {
        type vcam_t = Shot {
            shot: shot, cutscene: cutscene, id: id, target: target, cutscene_id: cutscene_id, used: used,
            ended: ended, shown: shown
        };
    }
    c_includes {
        // Kept C part: the frame-register walk to a shot's site (CORE-REQUESTS.md "attention lane,
        // determinism/attention/view_cameras").
        "determinism/attention/view_cameras/c_kept.h";
    }
}

/// View points' view_lock (C's &view_lock).
pub fn view_lock() -> Address {
    Address::new(view_lock_c() as usize)
}

/// C's srow_done over a Rust buffer: the length to push, 0 for none.
pub fn status_done(name: CText, out: &mut [u8], answer: c_int) -> c_int {
    status_done_c(name, out.as_mut_ptr().cast::<c_char>(), out.len(), answer)
}
