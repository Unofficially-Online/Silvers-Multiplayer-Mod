//! Layout of a captured builder part. The builder itself is described by the generated facts.
use x4::Address;

/// The append callback takes the entry and its embedded transform separately.
pub fn part_transform(entry: Address) -> Address {
    entry.offset(0x10)
}

/// Each cell in the octree's packed array occupies twelve bytes.
pub fn cell_count(bytes: usize) -> u64 {
    (bytes / 12) as u64
}

/// The collector's vtable entry used for snapshot replay.
pub fn collector_entry() -> Address {
    x4::image::address(x4::data::object_nav_octree_builder::proposed::site::VTABLE_COLLECT.rva)
}

/// Original collection method saved in the vtable before the gate arms.
pub fn collector() -> Address {
    x4::image::address(x4::data::object_nav_octree_builder::proposed::function::COLLECT.rva)
}

/// Resolve an object and take its reference.
pub fn object_lookup() -> Address {
    x4::image::address(x4::data::component_registry::function::FIND_POSITIONAL_REF.rva)
}

/// Grow the parts vector during replay.
pub fn append() -> Address {
    x4::image::address(x4::data::ptr_transform_vector::function::EMPLACE_REALLOCATE.rva)
}
