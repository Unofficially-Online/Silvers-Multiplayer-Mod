//! The C module's entry points, as C-ABI functions named x4vp_<name> (determinism/attention/view_points/rust.h wraps each in a
//! static C function of the C module's name and prototype, so every caller in the C unit is unchanged).
#![allow(unsafe_code)] // #[unsafe(no_mangle)] only

use core::ffi::{c_char, c_int, c_void};

use x4::call::ComputeAttention;
use x4::{Row, ffi};

use crate::state::*;
use crate::{evaluate, filters, install, latch, phantoms, rows, sites, status};

/// The address the patched call through our page reaches (C's view_attention).
pub fn attention_entry() -> *const c_void {
    core::ptr::with_exposed_provenance(x4vp_c_attention_entry())
}

/// The address the ConnectTo stub jumps to (C's view_connect_attention).
pub fn connect_attention_entry() -> *const c_void {
    core::ptr::with_exposed_provenance(x4vp_c_connect_entry())
}

unsafe extern "C" {
    safe fn x4vp_c_attention_entry() -> usize;
    safe fn x4vp_c_connect_entry() -> usize;
}

macro_rules! export {
    ($(fn $name:ident($($arg:ident : $t:ty),*) $(-> $r:ty)? $body:block)*) => {$(
        #[unsafe(no_mangle)]
        pub extern "C" fn $name($($arg: $t),*) $(-> $r)? $body
    )*};
}

export! {
    fn x4vp_roll() { evaluate::roll() }
    fn x4vp_evaluate(native: ComputeAttention, object: *mut c_void) -> c_int { evaluate::evaluate(native, object) }
    fn x4vp_row_trigger_depth(chain: *mut u32, depth: u32) -> u32 {
        if chain.is_null() {
            rows::trigger_depth(None, 0)
        } else {
            rows::trigger_depth(Some(ffi::slice_mut(chain, depth as usize)), depth as usize)
        }
    }
    fn x4vp_row_trigger_chain(chain: *mut u32) -> u32 {
        if chain.is_null() { rows::trigger_chain(None) } else { rows::trigger_chain(Some(ffi::slice_mut(chain, 4))) }
    }
    fn x4vp_row_trigger() -> u32 { rows::trigger() }
    fn x4vp_trigger_sites_ok() -> c_int { filters::trigger_sites_ok() as c_int }
    fn x4vp_trigger_match(trigger: u32) -> c_int { filters::trigger_match(trigger) }
    fn x4vp_trigger_apply(object: *mut c_void, index: c_int, result: *mut c_int) -> c_int {
        let mut kept = ffi::get(result);
        let replaced = filters::trigger_apply(object, index, &mut kept);
        if replaced {
            ffi::put(result, kept);
        }
        replaced as c_int
    }
    fn x4vp_triggers_arm(mode: c_int) -> c_int { filters::triggers_arm(mode) as c_int }
    fn x4vp_ui_rvas(raw: *const *mut c_void, got: u16, frames: *mut u32) -> u32 {
        let raw = ffi::slice(raw, got as usize);
        x4::stack::image_rvas(raw, ffi::slice_mut(frames, got as usize)) as u32
    }
    fn x4vp_ui_stack(frames: *mut u32, capacity: u32) -> u32 {
        filters::ui_stack(ffi::slice_mut(frames, capacity as usize)) as u32
    }
    fn x4vp_ui_scope_of(frames: *const u32, n: u32) -> u32 { filters::ui_scope_of(ffi::slice(frames, n as usize)) }
    fn x4vp_ui_scope() -> u32 { filters::ui_scope() }
    fn x4vp_ui_apply(object: *mut c_void, result: *mut c_int) -> c_int {
        let mut kept = ffi::get(result);
        let replaced = filters::ui_apply(object, &mut kept);
        if replaced {
            ffi::put(result, kept);
        }
        replaced as c_int
    }
    fn x4vp_ui_camera_ok() -> c_int { filters::ui_camera_ok() as c_int }
    fn x4vp_ui_arm(mode: c_int) -> c_int { filters::ui_arm(mode) as c_int }
    fn x4vp_row_note(object: *mut c_void, level: c_int, camera: c_int) { rows::row_note(object, level, camera) }
    fn x4vp_row(index: u64, out: *mut c_char, cap: usize) -> c_int {
        let mut row = Row::begin_c(out, cap);
        if !rows::row(index, &mut row) {
            return 0;
        }
        row.end()
    }
    fn x4vp_caller_add(trigger: u32, caller: u32) { rows::caller_add(trigger, caller) }
    fn x4vp_caller_note() { rows::caller_note() }
    fn x4vp_callers_text(out: *mut c_char, cap: usize) { rows::callers_text(ffi::slice_mut(out.cast::<u8>(), cap)) }
    fn x4vp_rows_arm() -> c_int { rows::rows_arm() as c_int }
    fn x4vp_attention_locked(native: ComputeAttention, object: *mut c_void) -> c_int {
        evaluate::attention_locked(native, object)
    }
    fn x4vp_attention(object: *mut c_void) -> c_int { evaluate::attention(object) }
    fn x4vp_arm(mode: c_int) -> c_int { install::arm(mode) as c_int }
    fn x4vp_owned() -> c_int { install::owned() as c_int }
    fn x4vp_check() -> c_int { install::check() as c_int }
    fn x4vp_restore() { install::restore() }
    fn x4vp_class_of(object: *mut c_void, klass: c_int) -> *mut c_void { evaluate::class_of(object, klass) }
    fn x4vp_zone_of(object: *mut c_void) -> *mut c_void { evaluate::zone_of(object) }
    fn x4vp_refresh_chain(object: *mut c_void) { evaluate::refresh_chain(object) }
    fn x4vp_point_chain_has(object: *const c_void) -> c_int { evaluate::point_chain_has(object) as c_int }
    fn x4vp_raise_chain(parent: *mut u8) { evaluate::raise_chain(parent) }
    fn x4vp_connect_attention(object: *mut c_void, level: c_int) { evaluate::connect_attention(object, level) }
    fn x4vp_stub_near() -> *mut u8 { sites::stub_near() }
    fn x4vp_occupied(player: *mut u8) -> *mut u8 { latch::occupied(player) }
    fn x4vp_source_arm(name: *const c_char) -> c_int { latch::source_arm(ffi::cstr(name)) as c_int }
    fn x4vp_present_arm(mode: f64) -> c_int { latch::present_arm(mode) as c_int }
    fn x4vp_index_of_slot(slot: u32) -> c_int { latch::index_of_slot(slot) }
    fn x4vp_mask_arm(mask: f64) -> c_int { latch::mask_arm(mask) as c_int }
    fn x4vp_extra_engine_lookup(saved: u64, runtime: *mut u64) -> *mut c_void {
        phantoms::extra_engine_lookup_c(saved, runtime)
    }
    fn x4vp_extra_arm(hop: f64, stagger: f64) -> c_int { phantoms::arm(hop, stagger) as c_int }
    fn x4vp_extra_route(saved: *const u64, stops: u32) -> c_int { phantoms::route(saved, stops) as c_int }
    fn x4vp_extra_latch(tick: u64, prev: *mut *mut c_void, prev_ids: *mut u64, prev_n: *mut u32) -> c_int {
        let mut former = [core::ptr::null_mut::<c_void>(); VIEW_EXTRA_MAX];
        let mut former_ids = [0u64; VIEW_EXTRA_MAX];
        let mut n = 0u32;
        let changed = phantoms::latch(tick, &mut former, &mut former_ids, &mut n);
        if changed {
            ffi::slice_mut(prev, VIEW_EXTRA_MAX).copy_from_slice(&former);
            ffi::slice_mut(prev_ids, VIEW_EXTRA_MAX).copy_from_slice(&former_ids);
        }
        ffi::put(prev_n, n);
        changed as c_int
    }
    fn x4vp_frame(tick: u64) -> c_int { latch::frame(tick) as c_int }
    fn x4vp_frame_latch(tick: u64, refresh: c_int) -> c_int { latch::frame_latch(tick, refresh != 0) as c_int }
    fn x4vp_frame_locked(tick: u64) -> c_int { latch::frame_locked(tick) as c_int }
    fn x4vp_status(out: *mut c_char, capacity: usize) -> c_int {
        let mut row = Row::begin_c(out, capacity);
        status::status(&mut row);
        row.end()
    }
}

/// The X4 functions view points require: the slot-703 implementations it redirects, SetAttention, ConnectTo.
static NEEDS: x4::module::Needs<13> = {
    use x4::data::*;
    x4::module::Needs([
        &positional::function::COMPUTE_ATTENTION,
        &object::function::COMPUTE_ATTENTION,
        &ship::function::COMPUTE_ATTENTION,
        &controllable::function::COMPUTE_ATTENTION,
        &room::function::COMPUTE_ATTENTION,
        &zone::function::COMPUTE_ATTENTION,
        &sector::function::COMPUTE_ATTENTION,
        &cluster::function::COMPUTE_ATTENTION,
        &component::function::HAS_CAMERA_ANCHOR,
        &walkable_module::function::COMPUTE_ATTENTION,
        &cutscene_anchor::function::COMPUTE_ATTENTION,
        &component::function::SET_ATTENTION,
        &component::function::CONNECT_TO,
    ])
};

/// Stop reason of a failed per-tick check (the gate's finish(97)).
const STOP_REASON: u32 = 97;

/// The module record the gate's registry takes (x4mod_v1): install = arm, on_tick = the frame's latch, owned = the
/// per-tick check (sites ours, pins, no foreign module), status, restore.
#[unsafe(no_mangle)]
pub static x4mod_view_points: x4::module::ModuleV1 = x4::module::ModuleV1 {
    abi: x4::module::ABI_V1,
    flags: x4::module::UI_THREAD | x4::module::BEFORE_FIRST_FRAME,
    stop_reason: STOP_REASON,
    need_count: 13,
    name: c"view_points".as_ptr(),
    needs: NEEDS.as_ptr(),
    install: x4vp_arm,
    on_tick: x4vp_frame,
    owned: x4vp_check,
    status: x4vp_status,
    restore: x4vp_restore,
};
