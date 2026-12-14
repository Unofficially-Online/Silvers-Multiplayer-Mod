//! Guarded view-bank reads and the exact ownership check before restoring a camera.
use x4::Address;

use super::c_api::{self as c, TableOut};
use super::types::{BANK_BYTES, CHAIN, Mark, RawPose};
use super::x4_needs as x;

/// Ask the test override first. Otherwise sample both pointers before calling IsClass.
pub fn is_zone(object: Address) -> i32 {
    if c::has_override() != 0 {
        return c::class_override(object, x::ZONE);
    }
    let Some(vtable) = c::non_null(object) else {
        return 0;
    };
    let Some(method) = c::non_null(vtable.offset(x::IS_CLASS)) else {
        return 0;
    };
    i32::from(c::is_class(method, object, x::ZONE))
}

/// Resolve the player camera and write each result as soon as its read completes.
pub fn player(bank: u32, out: TableOut) -> Option<()> {
    let universe = c::non_null(x::universe())?;
    let camera = out.read_camera(universe.offset(x::PLAYER))?;
    let table = x::table(camera, bank);
    out.set_table(table);
    read_table(table, &out)
}

/// Read a camera bank, exposing even partial results through the original outputs.
pub fn read_table(table: Address, out: &TableOut) -> Option<()> {
    let capacity = c::word(table.offset(x::CAPACITY))?;
    let count = out.read_count(table.offset(x::COUNT))?;
    let anchor = out.read_anchor(table)?;
    let storage = table.offset(x::ENTRIES);
    let entries =
        if capacity == u64::from(x::INLINE) { out.inline(storage) } else { out.read_entries(storage)? };
    let valid =
        !entries.is_null() && !anchor.is_null() && (2..=CHAIN as u64).contains(&count) && count <= capacity;
    valid.then_some(())
}

/// Update just one saved pose in the recorded bank, leaving the key and padding intact.
pub fn mark_pose(mark: &Mark, index: usize, pose: &[u8]) {
    let start = index * x::ENTRY + x::ENTRY_POSE;
    mark.bytes.bytes_mut()[start..start + size_of::<RawPose>()].copy_from_slice(pose);
}

/// Find the original camera again, trying the primary camera before the bounded list.
fn live(universe: Address, camera: Address) -> bool {
    if c::pointer(universe.offset(x::PLAYER)) == Some(camera) {
        return true;
    }
    let Some(count) = c::word(universe.offset(x::CAMERA_COUNT)) else {
        return false;
    };
    count <= x::CAMERAS_MAX as u64
        && (0..count as usize).any(|i| c::pointer(x::camera_at(universe, i)) == Some(camera))
}

/// Only restore an unchanged vector on a camera which is still present.
pub fn kept(mark: &Mark) -> bool {
    if c::base().is_null() {
        return false;
    }
    let Some(universe) = c::non_null(x::universe()) else {
        return false;
    };
    if !live(universe, mark.camera.get()) {
        return false;
    }
    let Some((entries, count, anchor)) = c::table_of(mark.camera.get(), mark.bank.get()) else {
        return false;
    };
    if entries != mark.entries.get() || anchor != mark.anchor.get() || count != u64::from(mark.count.get()) {
        return false;
    }
    let mut now = [0; BANK_BYTES];
    let bytes = &mut now[..count as usize * x::ENTRY];
    c::read_bytes(entries, bytes) && c::matches(mark, bytes)
}
