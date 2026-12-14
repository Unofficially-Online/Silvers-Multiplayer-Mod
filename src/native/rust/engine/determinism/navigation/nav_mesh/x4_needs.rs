//! Mesh-specific fields without a generated name.
use x4::Address;

/// The tile width in cells in the static navigation configuration.
pub fn tile_cells(config: Address) -> i32 {
    config.offset(4).load_plain()
}

/// The world-reset flag is set before cache teardown can wait on the build lock.
pub fn resetting(flags: Address) -> bool {
    !flags.is_null() && flags.load_plain::<u8>() & 8 != 0
}

/// Transform rows in a gathered geometry.
pub fn transform(part: Address) -> Address {
    part.offset(0x10)
}

/// Kind byte following the transform.
pub fn kind(part: Address) -> Address {
    part.offset(0x50)
}

/// Extra scalar after the two bounds vectors.
pub fn bounds_extra(bounds: Address) -> Address {
    bounds.offset(0x20)
}

/// Extra scalar after the six obstacle vectors.
pub fn obstacle_extra(obstacle: Address) -> Address {
    obstacle.offset(0x60)
}

/// The bucket array's past-the-end pointer follows its first pointer.
pub fn buckets_end(blocks: Address) -> Address {
    blocks.offset(0x10)
}

/// A zero child count lets the walk skip the bucket array altogether.
pub fn child_count(blocks: Address) -> Address {
    blocks.offset(0x20)
}

/// Published transform stored directly in an animated part.
pub fn own_pose(part: Address) -> Address {
    part.offset(0xf0)
}

/// Recast uses different fields from the navigation configuration passed to the gather.
pub fn recast_width(config: Address) -> f32 {
    let cells = config.offset(8).load_plain::<i32>();
    let size = config.offset(0x10).load_plain::<f32>();
    cells as f32 * size
}

/// A rebuild box stores the centre after its four half-extent components.
pub fn box_centre(params: Address) -> Address {
    params.offset(size_of::<[f32; 4]>())
}
