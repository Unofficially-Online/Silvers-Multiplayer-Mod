//! The modes, X4's vector of pointers and the descend filter's record, and the walk's numbers (C:
//! radar_walk/types.h).
use x4::c::Opaque;

/// Entries of check mode's own vector (C's RWALK_CHECK_MAX).
pub const CHECK_MAX: usize = 65536;
/// One view-cache bank's share of a component's view fields: bank * 0x80 (C's `<< 7` in rwalk_bank).
pub const BANK_SHIFT: u32 = 7;
/// Children ahead of a place whose objects the walk fetches first (C's `at + 8`).
pub const AHEAD_FAR: usize = 8;
/// Children ahead whose own vectors the walk fetches (C's `at + 4`).
pub const AHEAD_VECTOR: usize = 4;
/// Children ahead whose vector's first child the walk fetches (C's `at + 2`).
pub const AHEAD_FIRST: usize = 2;
/// The entry of X4's component filter that answers "accepts this object" (vtable slot 3 of the filter).
pub const FILTER_ACCEPTS_SLOT: usize = 3;

x4::c_enum! {
    /// What the scan's call does (native_gate_radar_walk).
    pub Mode: i32 {
        /// X4's own walk.
        OFF = 0,
        /// Our walk with prefetch.
        ON = 1,
        /// Both walks, compared; a difference turns the module off.
        CHECK = 2,
        /// Use pinned class answers when the descend filter is recognized.
        LEAN = 3,
        /// Compare lean results with the authoritative native walk.
        LEAN_CHECK = 4,
    }
}

/// X4's vector of object pointers (C's rwalk_vector): begin, end, end of room.
#[repr(C)]
pub struct Vector {
    /// The first entry.
    pub begin: Opaque,
    /// One past the last entry.
    pub end: Opaque,
    /// One past the room.
    pub room: Opaque,
}

/// The walk's descend filter (C's rwalk_descend): `after` 0 asks it before the accept filter (and drops the
/// child), else after it (only the child's children are dropped).
#[repr(C)]
pub struct Descend {
    /// X4's component filter.
    pub filter: Opaque,
    /// 0 before the accept filter, else after.
    pub after: u8,
    /// C's padding after `after`.
    pub pad: [u8; 7],
}

/// Byte offset of Vector's `end`.
pub const VECTOR_END: usize = core::mem::offset_of!(Vector, end);
/// Byte offset of Vector's `room`.
pub const VECTOR_ROOM: usize = core::mem::offset_of!(Vector, room);
/// Byte offset of Descend's `after`.
pub const DESCEND_AFTER: usize = core::mem::offset_of!(Descend, after);

/// X4's component filter's "accepts" entry: (filter, object) -> 1 to take it (C's rwalk_filter_fn).
pub type FilterFn = extern "C" fn(Opaque, Opaque) -> u8;
/// X4's growth of a full vector of pointers: (vector, place, &value) (C's rwalk_grow_fn).
pub type GrowFn = extern "C" fn(*mut Vector, *mut Opaque, *mut Opaque);
/// X4's walk: (component, out, accept, descend, clear) (C's rwalk_fn).
pub type WalkFn = extern "C" fn(Opaque, *mut Vector, Opaque, *mut Descend, u8);
