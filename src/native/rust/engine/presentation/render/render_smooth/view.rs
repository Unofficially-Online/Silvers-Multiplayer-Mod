//! Guarded reads of the step's view bank and the later draw.
use x4::mem::Plain;
use x4::{Address, image};

use super::state::bump;
use super::types::{Object, Pose, Raw};
use super::{c_api as c, x4_needs as x};

/// Preserve the native reader, including failures injected by a fixture.
pub fn read<T: Plain + Default>(at: Address) -> Option<T> {
    let mut value = T::default();
    let out = core::ptr::from_mut(&mut value).cast();
    (c::sample_c(at, out, size_of::<T>()) != 0).then_some(value)
}

/// Read the bank again on each draw, never substituting the saved index.
pub fn bank() -> Option<u32> {
    read(image::address(x::VIEW_INDEX))
}

/// The display reader checks the camera, anchor, table capacity and chain length.
pub struct Table {
    /// Camera identity.
    pub camera: Address,
    /// First table entry.
    pub entries: Address,
    /// Validated number of entries.
    pub count: u64,
}

/// Locate the bank without copying any entries yet.
pub fn table(bank: u32) -> Option<Table> {
    let mut camera = Address::NULL;
    let mut table = Address::NULL;
    let mut entries = Address::NULL;
    let mut anchor = Address::NULL;
    let mut count = 0;
    let ok = c::table_c(bank, &mut camera, &mut table, &mut entries, &mut count, &mut anchor);
    (ok != 0).then_some(Table { camera, entries, count })
}

/// Camera draw history belongs to one camera and one zone entry.
pub fn drawn_camera(bank: u32) -> Option<Raw> {
    let cam = c::camera();
    if cam.valid.get() == 0 {
        return None;
    }
    let current = table(bank)?;
    if current.camera != cam.camera.get() || u64::from(cam.zi.get()) >= current.count {
        return None;
    }
    let at = current.entries.offset(cam.zi.get() as usize * x::ENTRY);
    if read::<Address>(at)? != cam.zone.get() {
        return None;
    }
    finite_pose(at.offset(x::ENTRY_POSE))
}

/// Require all components used by the display layer to be finite.
fn finite_pose(at: Address) -> Option<Raw> {
    let raw: Raw = read(at)?;
    (c::finite(raw.as_ptr()) != 0).then_some(raw)
}

/// A valid NULL parent differs from a failed read.
pub fn parent(object: Address) -> Option<Address> {
    read(c::cache(object, c::bank.get()))
}

/// Zone and draw reads need no extra alignment test.
pub fn pose(object: Address) -> Option<Raw> {
    let block: Address = read(c::cache(object, c::bank.get()).offset(x::BLOCK))?;
    if block.is_null() {
        return None;
    }
    finite_pose(block)
}

/// Write the step pose and ID into the pending slot in order, even on a later rejection.
pub fn populate(slot: &Object, object: Address, expected: Address) -> Option<Address> {
    let cache = c::cache(object, c::bank.get());
    let parent = read::<Address>(cache)?;
    if !expected.is_null() && parent != expected {
        return None;
    }
    let block = read::<Address>(cache.offset(x::BLOCK))?;
    if block.is_null() || block.value() & 15 != 0 {
        return None;
    }
    if c::sample_c(block, slot.sim.as_ptr().cast(), size_of::<Raw>()) == 0
        || c::finite(slot.sim.get().as_ptr()) == 0
        || c::sample_c(object.offset(x::ID), slot.id.as_ptr().cast(), size_of::<u64>()) == 0
    {
        return None;
    }
    Some(parent)
}

/// Convert all sixteen stored floats with the shared display transform.
pub fn transform(raw: &Raw) -> Pose {
    let mut result = Pose::default();
    c::pose_from(raw.as_ptr(), &mut result);
    result
}

/// Validate both ends before clipping the range. Child reads stay interleaved with processing.
pub fn children(object: Address, cap: usize) -> Option<impl Iterator<Item = Address>> {
    let at = c::cache(object, c::bank.get()).offset(x::CHILDREN);
    let stride = size_of::<Address>();
    let begin = read::<Address>(at)?;
    let end = read::<Address>(at.offset(stride))?;
    let len = end.value().checked_sub(begin.value())?;
    if begin.is_null() || !len.is_multiple_of(stride) {
        return None;
    }
    let count = len / stride;
    if count > cap {
        bump(&c::capped);
    }
    Some((0..count.min(cap)).filter_map(move |i| read(begin.offset(i * stride))))
}
