//! Evaluations that are presentation, not simulation: those a camera handler or a cutscene shot asks for
//! (native_gate_view_triggers) and those the frame thread asks for inside a client-local scope
//! (native_gate_view_ui). 'block' keeps the object's current level; 'observe' only counts.
use core::ffi::{c_int, c_void};

use x4::data::{camera, component};
use x4::{bridge, image, mem, os, stack};

use crate::neighbours::*;
use crate::state::*;

/// Frames a scope test looks at.
pub const VIEW_UI_STACK: usize = 62;
/// The UI's local runtime IDs: the low 25 bits are the slot.
const RUNTIME_SLOT_MASK: u64 = 0x1ff_ffff;
/// scope_flags' query for this module (SCF_Q_VIEW).
const SCF_QUERY_VIEW: u32 = 0;
/// scf_quick: 1 = a stack with none of the bodies; 2 = the same, and the walk is made and compared.
const SCF_NONE: u32 = 1;
const SCF_COMPARE: u32 = 2;

/// Each trigger site is a 5-byte call to SetAttention ending at the listed return address.
pub fn trigger_sites_ok() -> bool {
    for &site in view_trigger_sites.iter() {
        let Some(call) = mem::read::<[u8; 5]>(image::p(site).wrapping_sub(5)) else { return false };
        if call[0] != 0xe8 {
            return false;
        }
        let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
        if site.wrapping_add(rel as u32) != component::function::SET_ATTENTION.rva {
            return false;
        }
    }
    true
}

/// Index of a trigger site, or -1.
pub fn trigger_match(trigger: u32) -> c_int {
    view_trigger_sites.iter().position(|&s| s == trigger).map_or(-1, |i| i as c_int)
}

/// True when the evaluation is replaced by the object's current level (*result).
pub fn trigger_apply(object: *mut c_void, index: c_int, result: &mut c_int) -> bool {
    if index < 0 {
        return false;
    }
    view_trigger_counts.bump_at(index as usize);
    if view_trigger_mode.get() != VIEW_TRIGGER_BLOCK {
        return false;
    }
    x4vp_c_vcam_note(view_trigger_sites[index as usize]); // a simulation cutscene's shot: a viewer from the next latch
    let Some(current) = mem::read_at::<c_int>(object.cast(), component::ATTENTION.offset) else {
        view_unreadable.bump();
        return false;
    };
    view_trigger_blocked.bump();
    *result = current;
    true
}

pub fn triggers_arm(mode: c_int) -> bool {
    // An identical re-arm (the UI reloads after the snapshot load) is accepted even after the first tick.
    if view_trigger_mode.get() != 0 {
        return view_trigger_mode.get() == mode;
    }
    if (mode != VIEW_TRIGGER_BLOCK && mode != VIEW_TRIGGER_OBSERVE)
        || view_installed.get() == 0
        || bridge::tick() != 0
        || os::thread_id() != bridge::ui_thread()
    {
        return false;
    }
    if !trigger_sites_ok() {
        view_stage.set(c"trigger_sites".as_ptr());
        return false;
    }
    view_trigger_counts.fill(0);
    view_trigger_blocked.set(0);
    view_trigger_mode.set(mode);
    true
}

/// The image return addresses of the evaluation's stack, innermost first.
pub fn ui_stack(frames: &mut [u32]) -> usize {
    if let Some(over) = view_ui_stack_override.get() {
        return over(frames.as_mut_ptr(), frames.len() as u32) as usize;
    }
    let mut raw = [core::ptr::null_mut::<c_void>(); VIEW_UI_STACK];
    let take = frames.len().min(VIEW_UI_STACK);
    let got = stack::capture(1, &mut raw[..take]);
    stack::image_rvas(&raw[..got], frames)
}

/// The stack's part of the scope.
pub fn ui_scope_of(frames: &[u32]) -> u32 {
    if frames.iter().any(|&f| camera::range::POST_EVENTS.holds(f)) {
        return VIEW_UI_CAMERA; // a camera event
    }
    if x4vp_c_probe_frame() != 0 {
        return VIEW_UI_NONE; // the probe's frame: canonical gate work
    }
    if x4vp_c_ui_depth() > 0 {
        return VIEW_UI_SLOT6;
    }
    for &f in frames {
        if x4::data::ui_controller::range::MOVE.holds(f) {
            return VIEW_UI_SLOT6;
        }
        if x4::data::game_render::range::MOVE.holds(f) {
            return VIEW_UI_RENDER;
        }
    }
    VIEW_UI_NONE
}

/// Which client-local scope the frame thread is in (VIEW_UI_NONE: the simulation's own).
pub fn ui_scope() -> u32 {
    if os::thread_id() != bridge::ui_thread() || view_refreshing.get() != 0 {
        return VIEW_UI_NONE;
    }
    if x4vp_c_pres_open() != 0 {
        return VIEW_UI_PRESENT;
    }
    let scope_thread = x4vp_c_scope_thread();
    if scope_thread != 0 && scope_thread == os::thread_id() {
        return VIEW_UI_VIEW;
    }
    if x4vp_c_dispatch_depth() > 0 {
        return VIEW_UI_DISPATCH;
    }
    if x4vp_c_render_in_slot() != 0 {
        return VIEW_UI_RENDER;
    }
    let quick = if view_ui_stack_override.get().is_some() { 0 } else { x4vp_c_scf_quick(SCF_QUERY_VIEW) };
    if quick == SCF_NONE {
        return ui_scope_of(&[]); // a stack with none of the bodies: the flags' part alone
    }
    let mut frames = [0u32; VIEW_UI_STACK];
    let n = ui_stack(&mut frames);
    let scope = ui_scope_of(&frames[..n]);
    if quick == SCF_COMPARE {
        x4vp_c_scf_compare(SCF_QUERY_VIEW, scope, ui_scope_of(&[]));
    }
    if x4vp_c_unwind_compare_on() != 0 && view_ui_stack_override.get().is_none() {
        let mut raw = [core::ptr::null_mut::<c_void>(); VIEW_UI_STACK];
        let mut old = [0u32; VIEW_UI_STACK];
        let got = os::capture_rtl(0, &mut raw);
        let m = stack::image_rvas(&raw[..got], &mut old);
        x4vp_c_unwind_compare_note((n > m) as c_int, ui_scope_of(&old[..m]), scope, bridge::tick());
    }
    scope
}

/// True when the evaluation is replaced by the object's current level (*result).
pub fn ui_apply(object: *mut c_void, result: &mut c_int) -> bool {
    let scope = ui_scope();
    if scope == VIEW_UI_NONE {
        return false;
    }
    view_ui_counts.bump_at(scope as usize);
    if let Some(runtime) = mem::read_at::<u64>(object.cast(), component::RUNTIME_ID.offset) {
        if x4vp_c_rid_local((runtime & RUNTIME_SLOT_MASK) as u32) != 0 {
            view_ui_local.bump();
            return false;
        }
    }
    if view_ui_mode.get() != VIEW_UI_BLOCK {
        return false;
    }
    let Some(current) = mem::read_at::<c_int>(object.cast(), component::ATTENTION.offset) else {
        view_unreadable.bump();
        return false;
    };
    view_ui_blocked.bump();
    *result = current;
    true
}

/// The camera scope's range as pinned: the entry spills rdx and rcx, a ret ends the body, ~Camera calls it.
pub fn ui_camera_ok() -> bool {
    let range = camera::range::POST_EVENTS;
    match mem::read::<[u8; 10]>(image::p(range.lo)) {
        Some(head) if head == camera::site::POST_EVENTS_ENTRY.original() => {}
        _ => return false,
    }
    match mem::read::<u8>(image::p(range.hi).wrapping_sub(1)) {
        Some(0xc3) => {}
        _ => return false,
    }
    let Some(call) = mem::read::<[u8; 5]>(image::p(camera::site::DESTRUCTOR_POST_CALL.rva)) else {
        return false;
    };
    if call[0] != 0xe8 {
        return false;
    }
    let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
    image::rel(camera::site::DESTRUCTOR_POST_CALL.rva + 5, rel) == camera::site::DESTRUCTOR_POST_CALL.target
}

/// Before the first admitted frame, on the frame thread, with view points installed.
pub fn ui_arm(mode: c_int) -> bool {
    if view_ui_mode.get() != 0 {
        return view_ui_mode.get() == mode; // identical re-arm after a UI reload
    }
    if (mode != VIEW_UI_BLOCK && mode != VIEW_UI_OBSERVE)
        || view_installed.get() == 0
        || bridge::tick() != 0
        || os::thread_id() != bridge::ui_thread()
    {
        return false;
    }
    if !ui_camera_ok() {
        view_stage.set(c"ui_camera".as_ptr());
        return false;
    }
    view_ui_counts.fill(0);
    view_ui_blocked.set(0);
    view_ui_local.set(0);
    view_ui_mode.set(mode);
    true
}
