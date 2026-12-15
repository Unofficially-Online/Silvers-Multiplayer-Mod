//! Registry bit positions and the lifecycle sentinel absent from the generated facts.

/// Each bucket starts with the component pointers in slot order.
pub const BUCKET_OBJECT_BYTES: usize = size_of::<u64>();
/// Bit position of the first slot's flag nibble in the flags word.
pub const SLOT_FLAGS_FIRST_BIT: u32 = 16;
/// Bits used by one slot.
pub const SLOT_FLAGS_WIDTH: u32 = 4;
/// The component has reached the dead lifecycle state.
pub const LIFECYCLE_DEAD: u8 = 2;
