//! Radar layout checked at arm by the scan and unit maker pins in the kept site code.
//! The checker and both constant implementations have independent byte pins.

/// Component virtual method used by the containment checker.
pub const CONTAIN_SLOT: usize = 616;
/// Object flags read by the scan before the unit call.
pub const FLAGS: usize = 0x1e4;
/// Objects skipped by the scan.
pub const SKIP: u32 = 0x20000;
/// First critical section and distance to the next.
pub const LOCKS: usize = 0x88;
/// Size of one bucket lock.
pub const LOCK_STRIDE: usize = 0x28;
/// First tree in the worker.
pub const TREES: usize = 0x2890;
/// Distance between bucket trees.
pub const TREE_STRIDE: usize = 0x40;
/// Object identifier and tree root offsets.
pub const ID: usize = 8;
/// Root pointer within a tree.
pub const ROOT: usize = 8;
/// Child pointers, key and value in a node.
pub const LEFT: usize = 8;
/// Right subtree.
pub const RIGHT: usize = 16;
/// Lookup key.
pub const KEY: usize = 32;
/// Unit returned by the lookup.
pub const UNIT: usize = 40;
