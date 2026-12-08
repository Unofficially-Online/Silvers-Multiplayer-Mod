//! What this module asks of the C modules around it (determinism/attention/view_points/rust.h defines each as a one-line wrapper
//! of the C static it names). Declared `safe`: each is a plain C function of plain values, checked by the C
//! compiler against the static it wraps; the one `unsafe extern` below asserts these signatures match.
#![allow(unsafe_code)]

use core::ffi::c_int;

use x4::Component;

unsafe extern "C" {
    // determinism/attention/view_cameras.h: the simulation's own cutscene cameras as viewers.
    pub safe fn x4vp_c_vcam_shown() -> u32;
    pub safe fn x4vp_c_vcam_anchors();
    pub safe fn x4vp_c_vcam_note(site: u32);
    pub safe fn x4vp_c_vcam_stop();
    pub safe fn x4vp_c_vcam_latch();
    // determinism/attention/hybrid.h: hybrid sectors.
    pub safe fn x4vp_c_hyb_point_counts(index: u32, object: Option<Component>) -> c_int;
    pub safe fn x4vp_c_hyb_latch_skip(slot_index: u32) -> c_int;
    pub safe fn x4vp_c_hyb_latch_own(slot_index: u32) -> c_int;
    pub safe fn x4vp_c_hyb_latch_begin(tick: u64) -> c_int;
    pub safe fn x4vp_c_hyb_latch_check();
    pub safe fn x4vp_c_hyb_view_index_set(index: c_int);
    // core/scope_flags.h.
    pub safe fn x4vp_c_scf_quick(query: u32) -> u32;
    pub safe fn x4vp_c_scf_compare(query: u32, walk: u32, flags: u32);
    // The frame thread's scope flags (other modules' volatile LONGs, read with InterlockedCompareExchange as C).
    pub safe fn x4vp_c_probe_frame() -> c_int;
    pub safe fn x4vp_c_ui_depth() -> c_int;
    pub safe fn x4vp_c_pres_open() -> c_int;
    pub safe fn x4vp_c_scope_thread() -> u32;
    pub safe fn x4vp_c_dispatch_depth() -> c_int;
    pub safe fn x4vp_c_render_in_slot() -> c_int;
    pub safe fn x4vp_c_unwind_compare_on() -> c_int;
    pub safe fn x4vp_c_unwind_compare_note(longer: c_int, old_answer: u32, new_answer: u32, tick: u64);
    // determinism/creation/runtime_ids.h, determinism/creation/world_identity.h.
    pub safe fn x4vp_c_rid_local(slot: u32) -> c_int;
    pub safe fn x4vp_c_identity_key(runtime: u64, klass: &mut u32) -> u64;
    pub safe fn x4vp_c_key_none() -> u32;
    // players/input/pilot_inputs.h, players/slots/pilot_death.h, players/slots/pilot_slots.h.
    pub safe fn x4vp_c_slot_count() -> u32;
    pub safe fn x4vp_c_slot(index: u32, object: &mut *mut u8, runtime: &mut u64) -> c_int;
    pub safe fn x4vp_c_slot_someone(slot: u32, tick: u64) -> c_int;
    pub safe fn x4vp_c_dead_suit(slot: u32, runtime: &mut u64) -> Option<Component>;
    pub safe fn x4vp_c_view_present() -> c_int;
    pub safe fn x4vp_c_view_present_set(mode: c_int);
    pub safe fn x4vp_c_reverse(saved: u64) -> u64;
    // The X4 code this module patches: x4/patch.h sites and x4_require, C (rust.h, as the C module's sites.h).
    pub safe fn x4vp_c_pins() -> c_int;
    pub safe fn x4vp_c_site_state(index: u32) -> c_int;
    pub safe fn x4vp_c_call_state() -> c_int;
    pub safe fn x4vp_c_connect_state() -> c_int;
    pub safe fn x4vp_c_connect_installed() -> c_int;
    pub safe fn x4vp_c_page_near() -> *mut u8;
    pub safe fn x4vp_c_install_patches() -> c_int;
    pub safe fn x4vp_c_remove_patches() -> c_int;
}
