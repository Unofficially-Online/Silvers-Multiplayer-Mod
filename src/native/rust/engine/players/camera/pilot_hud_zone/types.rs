//! The HUD zone's own bounds and bits (types.h keeps their C twins; c_api.rs compares them).
use x4::c::Opaque;

/// Parents walked up to a zone, and nodes walked across the map in one step (PHZ_DEPTH).
pub const DEPTH: u32 = 24;
/// Nodes of the manager's sources map walked in one pass (PHZ_NODES).
pub const NODES: u32 = 512;
/// Scanners rescanned in one pass at most (PHZ_SCANNERS).
pub const SCANNERS: usize = 64;
/// A forced rescan on slot k's highway at most once per this many scope passes (PHZ_SECTION_PASSES).
pub const SECTION_PASSES: u32 = 30;
/// The deferred bit of a changedzone event (PHZ_DEFER_ZONE).
pub const DEFER_ZONE: i32 = 1;
/// The deferred bit of a changedhighwaysection event (PHZ_DEFER_SECTION).
pub const DEFER_SECTION: i32 = 2;
/// A node's sources vector longer than this is taken as unreadable (C's `8u * 4096u`).
pub const SOURCES_SPAN_BYTES: usize = 8 * 4096;
/// One source pointer in a node's sources vector.
pub const SOURCE_BYTES: usize = 8;
/// The four scanner vtables the pins check (PHZ_VTABLES).
pub const VTABLES: usize = 4;
/// The pinned functions (PHZ_PIN_COUNT).
pub const PINS: usize = 6;

/// C's phz_scan_fn: a scanner's slot 570, re-anchor to the player and rescan (source, old player).
pub type Scan = extern "C" fn(Opaque, Opaque);
