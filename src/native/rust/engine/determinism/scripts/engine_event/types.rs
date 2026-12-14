//! Engine event's limits and X4's removal type (C: determinism/scripts/engine_event/types.h).
use x4::c::{Opaque, c_int};

/// Ticks behind the window's take before the first repair pass (C's EEV_REPAIR_AFTER).
pub const REPAIR_AFTER: u64 = 30;
/// Ticks between two repair passes: 5 minutes at 30 a second (C's EEV_PERIOD).
pub const PERIOD: u64 = 9_000;
/// Seconds from now until a posted refresh event is due (C's EEV_DUE).
pub const DUE: f64 = 1.0;
/// Tree nodes one pass walks at most (C's EEV_NODES_MAX).
pub const NODES_MAX: u32 = 200_000;
/// Pending events of one ship read at most (C's EEV_EVENTS_MAX).
pub const EVENTS_MAX: u64 = 4_096;
/// Bytes of the stub at the page's start (C's EEV_STUB).
pub const STUB: usize = 17;
/// Steps one tree walk down or up takes at most (C's literal 128u).
pub const TREE_DEPTH: u32 = 128;
/// Controllers of one chain tried at most (C's literal 16u).
pub const CHAIN_STEPS: u32 = 16;
/// The pending events' removal: (source, event type, before; -1: all) (C's eev_remove_fn).
pub type RemoveFn = extern "C" fn(Opaque, c_int, f64);
/// A controller's IsClass(class id) (vtable slot controller::slot::IS_CLASS).
pub type IsClassFn = extern "C" fn(*mut core::ffi::c_void, c_int) -> u8;
/// A controller's next controller in its ship's chain (vtable slot controller::slot::NEXT).
pub type NextFn = extern "C" fn(*mut core::ffi::c_void) -> *mut core::ffi::c_void;
