//! Pilot bomb's own constants (C: the PBOMB_* values of ours).

/// The stop reason a lost vtable slot or a failed scope end reports (PBOMB_STOP_REASON).
pub const STOP_REASON: u32 = 258;
/// A launcher without a shoot controller (PBOMB_CLASS_NONE).
pub const CLASS_NONE: usize = 0;
/// A launcher with the player's bomb shoot controller (PBOMB_CLASS_PLAYER).
pub const CLASS_PLAYER: usize = 1;
/// A launcher with the mindless controller (PBOMB_CLASS_MINDLESS).
pub const CLASS_MINDLESS: usize = 2;
/// A launcher with any other controller (PBOMB_CLASS_OTHER).
pub const CLASS_OTHER: usize = 3;
/// The controller classes counted (PBOMB_CLASSES).
pub const CLASSES: usize = 4;
/// The bytes of a player's pick block (PBOMB_PICK_BYTES).
pub const PICK_BYTES: usize = 0x40;
/// The pick's distance when there is none (the C's -1).
pub const NO_PICK_DISTANCE: f32 = -1.0;
/// The raw picks' distance before any capture (the C's -2).
pub const NO_RAW_DISTANCE: f32 = -2.0;
/// A stock record's most events (pilot_stock's PSTK_EVENTS_MAX).
pub const EVENTS_MAX: usize = 31;

/// One input event of a stock record (pilot_stock's pstk_event): the layout only.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Event {
    /// Action, state, range or space.
    pub kind: u8,
    /// X4's input id.
    pub id: u16,
    /// State/space 0|1, a range's float bits, an action 0.
    pub value: u32,
}

/// A stock record (pilot_stock's pstk_record): the layout only (the capture writes its pick fields through
/// pilot_stock's C).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Record {
    /// The record's flags.
    pub flags: u8,
    /// The capture's tick, low 16 bits.
    pub capture16: u16,
    /// The cursor.
    pub cursor: [f32; 3],
    /// The aim.
    pub aim: [f32; 3],
    /// The steering mode.
    pub steer: u8,
    /// The view.
    pub view: u8,
    /// The field of view.
    pub fov: f32,
    /// The target.
    pub target: u64,
    /// Events used.
    pub count: u32,
    /// The events.
    pub events: [Event; EVENTS_MAX],
    /// The pick.
    pub pick: u64,
    /// The pick's point.
    pub pick_point: [f32; 4],
    /// The pick's vector.
    pub pick_vector: [f32; 4],
    /// The pick's distance.
    pub pick_distance: f32,
    /// A ledger is there.
    pub has_ledger: u8,
    /// The ledger.
    pub ledger: u32,
}
