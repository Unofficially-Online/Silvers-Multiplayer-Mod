//! The HUD events the module raises and their names as X4's UI knows them.
use core::ffi::CStr;

/// weaponGroupChanged.
pub const WEAPONS: i32 = 1;
/// teleportSucceeded.
pub const SHIP: i32 = 2;
/// One past the last kind (C: HUDEV_KINDS).
pub const KINDS: usize = 3;

/// X4's event names by kind (kind 0 has none).
pub const NAMES: [&CStr; KINDS] = [c"", c"weaponGroupChanged", c"teleportSucceeded"];

/// The mission hint event's size in bytes (C: HUDEV_HINT_SIZE).
pub const HINT_BYTES: usize = 0x20;
/// The alignment X4's allocator is asked for.
pub const HINT_ALIGNMENT: u32 = 16;
/// Where the hint event holds the mission's ID (C: HUDEV_HINT_MISSION).
pub const HINT_MISSION: usize = 0x18;
