//! The fixture's fixed size and the view codes carried in a join.
use x4::Address;

/// Six ships of each faction, in manifest order.
pub const ACTORS: usize = 12;
/// Zeroed view, including a capture without a fixture.
pub const UNSET: u32 = 0;
/// Navigation controller with its validated agent.
pub const NAV: u32 = 1;
/// Wreck with a deceleration controller.
pub const DRIFT: u32 = 2;
/// Ship without a controller.
pub const BARE: u32 = 3;
/// Controller didn't qualify as navigation or drift.
pub const OTHER: u32 = 4;
/// The imported object could no longer be identified.
pub const LOST: u32 = 5;
/// Number of names including the unset view.
pub const VIEWS: u32 = 6;

/// A controller view at the time of the bind.
#[derive(Clone, Copy)]
pub struct View {
    /// One of the view codes in the join package.
    pub kind: u32,
    /// Agent slots only for navigation.
    pub slots: Address,
}

impl View {
    /// A view which cannot register an agent.
    pub const fn without_agent(kind: u32) -> Self {
        Self { kind, slots: Address::NULL }
    }
}
