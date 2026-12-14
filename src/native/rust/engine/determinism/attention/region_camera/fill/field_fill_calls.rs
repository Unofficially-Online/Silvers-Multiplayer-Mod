//! field_fill's call table (C's rc_fill_calls_t): X4's record position, the pending tree's emplace, new node and
//! construct, sized delete, entry refresh and resource area. The caller takes one snapshot of all seven.
use core::ffi::{c_char, c_uint};

use x4::c::Opaque;
use x4::data::{region, region_entry, region_record, std};

use super::super::c_api::test_fill_calls;

/// A record's place (record, out 16 floats, zone, cell, late) (C's position, 0xee5b30).
pub type PositionFn = extern "C" fn(Opaque, *mut f32, Opaque, Opaque, u8);
/// The pending tree's emplace (tree, out, hint, &key, record) (C's emplace, 0xf33dd0).
pub type EmplaceFn = extern "C" fn(Opaque, Opaque, Opaque, *mut Opaque, Opaque) -> Opaque;
/// A new node of the pending tree (tree) (C's node, 0x6976e0).
pub type NodeFn = extern "C" fn(Opaque) -> Opaque;
/// A node's value built from {key, record} (at, &key, record) (C's construct, 0xf35460).
pub type ConstructFn = extern "C" fn(Opaque, *mut Opaque, Opaque);
/// The sized delete (node, size) (C's release, 0x174f310).
pub type ReleaseFn = extern "C" fn(Opaque, usize);
/// An entry's refresh (entry) (C's refresh, 0xee6a80).
pub type RefreshFn = extern "C" fn(Opaque);
/// A node's resource area (sector, pos, wares, a, b, c, d, e, factor) (C's area, 0x78a690).
pub type AreaFn =
    extern "C" fn(Opaque, *mut f32, Opaque, c_char, c_char, c_char, c_char, c_uint, *mut f32) -> Opaque;

/// The call table (C's rc_fill_calls_t, field for field).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct FillCalls {
    /// A record's place.
    pub position: Option<PositionFn>,
    /// The pending tree's emplace.
    pub emplace: Option<EmplaceFn>,
    /// A new node of the pending tree.
    pub node: Option<NodeFn>,
    /// A node's value.
    pub construct: Option<ConstructFn>,
    /// The sized delete.
    pub release: Option<ReleaseFn>,
    /// An entry's refresh.
    pub refresh: Option<RefreshFn>,
    /// A node's resource area.
    pub area: Option<AreaFn>,
}

impl FillCalls {
    /// The table now: the test's (rc_fill_test) or X4's functions (C's rc_fill_calls()).
    pub fn now() -> Self {
        if let Some(calls) = test_fill_calls() {
            return calls;
        }
        Self {
            position: region_record::proposed::pin::GET_POSITION.entry().as_c_fn(),
            emplace: std::proposed::function::TREE_EMPLACE_HINT.entry().as_c_fn(),
            node: std::proposed::function::TREE_NEW_NODE.entry().as_c_fn(),
            construct: std::proposed::pin::TREE_CONSTRUCT_VALUE.entry().as_c_fn(),
            release: std::proposed::pin::FREE_NODE.entry().as_c_fn(),
            refresh: region_entry::proposed::function::REFRESH.entry().as_c_fn(),
            area: region::proposed::function::GET_RESOURCE_AREA.entry().as_c_fn(),
        }
    }
}
