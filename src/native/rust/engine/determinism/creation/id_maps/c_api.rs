//! The C load hook calls the selected allocator implementation under the same lock in both builds.
use core::ffi::c_int;

use x4::c::*;
use x4::{Address, CText};

use super::x4_needs as layout;
use super::{banks_rebuild, lua_export};

/// Snapshot and result of rebuilding one map. The status writer reads this C-compatible record.
#[repr(C)]
pub struct Report {
    /// Successful canonicalization, including the already-empty case.
    pub done: u32,
    /// Bank containing a live entry above bank zero.
    pub why_bank: u32,
    /// Live slots retained.
    pub used: u32,
    /// Free slots rebuilt.
    pub unused: u32,
    /// Empty higher banks detached.
    pub dropped: u32,
    /// Live count before the reset.
    pub live_before: u32,
    /// Free count before the reset.
    pub free_before: u32,
    /// Head before the reset.
    pub head_before: u32,
    /// Tail before the reset.
    pub tail_before: u32,
    /// Next handle before the reset.
    pub next_before: u64,
    /// Next handle after the reset.
    pub next_after: u64,
    /// Digest of the untouched live handles.
    pub used_digest: u64,
    /// Static outcome name.
    pub why: CText,
}

x4::c_api! {
    module "determinism/creation/id_maps" prefix x4idm;
    functions {
        fn idm_next(map: *mut u8) -> u64 = banks_rebuild::next(Address::new(map as usize));
        fn idm_canon(map: *mut u8, r: *mut Report) -> c_int = {
            let result = banks_rebuild::canonical(Address::new(map as usize));
            let done = result.done;
            slice_mut(r, 1)[0] = result;
            done as c_int
        };
    }
    lua {
        lua_id_maps = lua_export::arm;
        lua_id_maps_status = lua_export::status;
    }
    imports {
        fn arm_c() -> c_int = "accept_ui() && idm_arm()";
        fn status_c(name: *const c_char, out: *mut c_char, capacity: usize) -> c_int =
            "srow_done(name, out, capacity, idm_status(out, capacity))";
    }
    constants {
        IDM_BANKS = layout::BANKS;
        IDM_BANK_SLOTS = layout::BANK_SLOTS;
        IDM_BANK_BYTES = layout::BANK_BYTES;
        IDM_GENERATION = layout::GENERATION;
        IDM_F_INSERTS = layout::INSERTS;
        IDM_F_LIVE = layout::LIVE;
        IDM_F_FREE = layout::FREE;
        IDM_F_PEAK = layout::PEAK;
        IDM_F_GENERATION = layout::MAP_GENERATION;
        IDM_F_HEAD = layout::HEAD;
        IDM_F_TAIL = layout::TAIL;
        IDM_F_BANKS = layout::BANK_ARRAY;
    }
    layouts {
        type idm_result_t = Report {
            done: done, why_bank: why_bank, used: used, unused: unused, dropped: dropped,
            live_before: live_before, free_before: free_before, head_before: head_before, tail_before: tail_before,
            next_before: next_before, next_after: next_after, used_digest: used_digest, why: why
        };
    }
    c_includes {
        "determinism/creation/id_maps/c_kept.h";
    }
}
