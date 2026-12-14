//! What a STEER record carries of a steering model and its behaviours: C's tables join_steer_ranges and
//! join_steer_classes (session/join/join_world/steering.h, kept C: the capture and the admission read them by
//! name), reached through imports, and the counts the shape check derives from them (C's join_steer_bytes,
//! join_steer_class_of).
use super::c_api;
use super::records::{SteerClass, SteerRange};

/// STEERPT's points: ROUTE point records with list 2 (C's JOIN_STEER_LIST).
pub const STEER_LIST: u16 = 2;
/// The model's carried ranges (C's JOIN_STEER_NRANGES).
pub const STEER_NRANGES: usize = 14;
/// The behaviour classes this build knows (C's JOIN_STEER_NCLASSES).
pub const STEER_NCLASSES: usize = 13;

/// join_steer_bytes: the carried bytes of these ranges (a vector range carries 12 of each 16).
pub fn steer_bytes(ranges: &[SteerRange]) -> u32 {
    ranges
        .iter()
        .map(|r| if r.vectors != 0 { u32::from(r.len) / 16 * 12 } else { u32::from(r.len) })
        .fold(0u32, u32::wrapping_add)
}

/// The model's carried ranges (C's join_steer_ranges, read in place).
pub fn steer_ranges() -> &'static [SteerRange] {
    x4::c::slice(c_api::steer_ranges_c(), STEER_NRANGES)
}

/// The model's carried bytes: join_steer_bytes(join_steer_ranges, JOIN_STEER_NRANGES).
pub fn steer_model_bytes() -> u32 {
    steer_bytes(steer_ranges())
}

/// Find the first matching vtable in the build's behaviour class table.
pub fn class_index(vtable: u32) -> Option<usize> {
    x4::c::slice(c_api::steer_classes_c(), STEER_NCLASSES).iter().position(|c| c.vtable == vtable)
}

/// Return the class description used to capture, validate and restore this behaviour.
pub fn steer_class_of(vtable: u32) -> Option<SteerClass> {
    let i = class_index(vtable)?;
    Some(x4::c::slice(c_api::steer_classes_c(), STEER_NCLASSES)[i])
}
