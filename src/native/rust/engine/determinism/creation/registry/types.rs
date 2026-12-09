//! The actor slots' numbers and roles (C: determinism/creation/registry/types.h).

/// Slots 1..=12: the battle fixture's ships.
pub const FIXTURE_COUNT: u32 = 12;
/// The first dock anchor slot.
pub const DOCK_FIRST: u32 = 13;
/// The last dock anchor slot.
pub const DOCK_LAST: u32 = 14;
/// The first dynamic ship slot (the construction fixture's reservations).
pub const DYNAMIC_FIRST: u32 = 15;
/// How many dynamic ship slots there are.
pub const DYNAMIC_COUNT: u32 = 16;
/// The highest slot number, and the length of the per-slot arrays.
pub const CAPACITY: u32 = DYNAMIC_FIRST + DYNAMIC_COUNT - 1;
/// The per-slot arrays' length as an index bound.
pub const SLOTS: usize = CAPACITY as usize;
/// Set in a dynamic ship's RNG identity, so it never equals a slot number.
pub const DYNAMIC_IDENTITY_BIT: u64 = 1 << 63;

x4::c_enum! {
    /// What an actor slot holds (C's enum actor_role).
    pub ActorRole: u32 {
        /// Nothing.
        NONE = 0,
        /// One of the battle fixture's ships.
        FIXTURE_SHIP = 1,
        /// A dock anchor.
        DOCK_ANCHOR = 2,
        /// A dynamic ship the construction fixture reserved.
        DYNAMIC_SHIP = 3,
    }
}

x4::c_enum! {
    /// native_gate_path_lean, the lean pathing switch (C's int lean_mode; C may write any value).
    pub LeanMode: i32 {
        /// Off: the observer check is C's locked read.
        OFF = 0,
        /// On: the observer check is a plain read.
        ON = 1,
        /// Check: on, and actor_all and path_parallel count the differences (lean_hint_bad).
        CHECK = 2,
    }
}
