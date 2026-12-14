//! The C unit keeps the permanent storage. All offsets below have matching checks in x4/unwind/b5.h.
use core::ffi::c_char;
use core::sync::atomic::{AtomicI32, AtomicI64, Ordering};

use crate::Ptr;
use crate::thunk::registration::Function;

/// A function record is also the address Windows returns during a walk.
#[repr(C)]
pub(super) struct Entry {
    pub function: Function,
    pub base: u64,
    pub name: *const c_char,
    pub begin: *const u8,
    pub size: u32,
    pub site: u32,
    pub root: u32,
    pub image: *const u8,
    pub info: *mut u8,
    pub info_size: u32,
    pub crossed: AtomicI64,
    pub odd: AtomicI64,
    pub added: i32,
}

/// A permanent arena of unwind metadata, allocated near the code it describes.
#[repr(C)]
pub(super) struct Arena {
    pub at: *mut u8,
    pub used: u32,
}

/// A single committed region remembered for the audit.
#[repr(C)]
pub(super) struct Region {
    pub base: usize,
    pub size: usize,
    pub protect: u32,
}

/// A private snapshot of an unwind recipe. Shared seq and memo words use atomic accesses.
#[derive(Default)]
#[repr(C)]
pub(super) struct Recipe {
    pub seq: i32,
    pub epoch: i32,
    pub rip: u64,
    pub delta: i32,
    pub guard_delta: i32,
    pub offsets: [i32; 8],
    pub mask: u8,
    pub guard: u8,
    pub entry: *mut Entry,
    pub memo: i64,
    pub code: [u8; 32],
}

type Added = extern "C" fn(*const Entry, *const u8, u32, i32);

/// Only the pointer list is immutable. No borrow of an entry or a cache slot spans a callback.
#[repr(C)]
pub(super) struct Runtime {
    pub lock: Ptr,
    pub entries: *mut Entry,
    pub count: &'static AtomicI32,
    pub arenas: *mut Arena,
    pub why: *mut *const c_char,
    pub hook: *const Option<Added>,
    pub epoch: &'static AtomicI32,
    pub mode: &'static AtomicI32,
    pub captures: &'static AtomicI64,
    pub faults: &'static AtomicI64,
    pub hits: &'static AtomicI64,
    pub misses: &'static AtomicI64,
    pub learned: &'static AtomicI64,
    pub verified: &'static AtomicI64,
    pub failures: &'static AtomicI64,
    pub clock_state: &'static AtomicI32,
    pub first_counter: *mut i64,
    pub first_cycles: *mut u64,
    pub cycles: &'static AtomicI64,
    pub image_state: &'static AtomicI32,
    pub table: *mut *const Function,
    pub table_count: *mut u32,
    pub image_base: *mut u64,
    pub image_span: *mut u64,
    pub own_state: &'static AtomicI32,
    pub own_base: *mut u64,
    pub own_span: *mut u64,
    pub regions: *mut Region,
    pub region_count: *mut u32,
}

const _: () = {
    assert!(size_of::<Entry>() == 104 && core::mem::offset_of!(Entry, crossed) == 80);
    assert!(size_of::<Recipe>() == 112 && core::mem::offset_of!(Recipe, memo) == 72);
    assert!(size_of::<Arena>() == 16 && size_of::<Region>() == 24);
    assert!(size_of::<Runtime>() == 29 * 8);
};

/// C's InterlockedIncrement64. Count even the capture that wraps the signed counter.
pub(super) fn increment(word: &AtomicI64) -> i64 {
    word.fetch_add(1, Ordering::SeqCst).wrapping_add(1)
}

// The engine exports these under the prototypes checked by the generated C shell. The functions operate on
// the very same table as their C callers. The core never constructs another engine or a private copy of it.
unsafe extern "C" {
    /// The active build or synthetic exception directory address.
    pub(super) safe fn x4uw_unwind_pdata_rva_now() -> u32;
    /// The selected directory length in bytes.
    pub(super) safe fn x4uw_unwind_pdata_size_now() -> u32;
    /// Check the directory and publish the number of runtime function records.
    pub(super) fn x4uw_unwind_image_table(base: *const u8, count: *mut u32) -> *const Function;
    /// The engine limit on the distance between code and its metadata.
    pub(super) safe fn x4uw_unwind_reach(a: *const u8, b: *const u8) -> i32;
    /// Invalidate recipes from an earlier generation of registrations.
    pub(super) safe fn x4uw_unwind_fast_new_epoch();
    /// Recognize the address of one of our permanent function records.
    pub(super) safe fn x4uw_unwind_entry_of(function: *const Function) -> *mut Entry;
    /// Check the return above a registered stub against its original destination.
    pub(super) fn x4uw_unwind_return_plausible(entry: *const Entry, rip: u64) -> i32;
    /// Look up a frame using the engine cache or the Windows fallback.
    pub(super) fn x4uw_unwind_lookup(pc: u64, base: *mut u64) -> *mut Function;
    /// The cache slot of a nonvolatile integer register, or minus one.
    pub(super) safe fn x4uw_unwind_fast_index(reg: u32) -> i32;
    /// Identify the register guarding this frame, following chained records.
    pub(super) fn x4uw_unwind_fast_frame_register(base: u64, function: *const Function) -> i32;
    /// Select a permanent slot by return address and bounded probe number.
    pub(super) safe fn x4uw_unwind_fast_slot(rip: u64, probe: u32) -> *mut Recipe;
    /// Copy a matching cache entry and verify its sequence before returning it.
    pub(super) fn x4uw_unwind_fast_find(
        rip: u64,
        epoch: i32,
        out: *mut Recipe,
        found: *mut *mut Recipe,
    ) -> i32;
    /// Compute the wrapping low-word sum of the completed walk.
    pub(super) fn x4uw_unwind_frame_hash(frames: *mut Ptr, count: u16) -> u32;
}
