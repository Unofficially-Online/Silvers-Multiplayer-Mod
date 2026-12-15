//! Layout of the start_conversation action and the manager's pending requests.

/// Vtable of the start action on the reference build.
pub const START_VTABLE: u32 = 0x2c0dd78;
/// Execute in that table.
pub const START_SLOT: u32 = 3;
/// Expected Execute function on the reference build.
pub const START_FN: u32 = 0xbc6fc0;
/// Manager offset of the vector the action appends to.
pub const START_QUEUE: u32 = 0x1c0;
