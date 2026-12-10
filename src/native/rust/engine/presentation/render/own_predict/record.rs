//! pilot_stock's stock record as own predict reads it (pstk_record, pstk_event; laid out as the C's).
use super::c_api::EVENTS_MAX;

/// One input event of a stock record (pilot_stock's pstk_event).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Event {
    /// Action, state, range or space.
    pub kind: u8,
    /// X4's input id.
    pub id: u16,
    /// State/space 0|1, a range's float bits, an action 0.
    pub value: u32,
}

/// A stock record (pilot_stock's pstk_record).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Record {
    /// The record's flags (PSTK_FLAG_*).
    pub flags: u8,
    /// The capture's tick, low 16 bits.
    pub capture16: u16,
    /// X4's cursor steering outputs (with the cursor flag).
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

impl Record {
    /// All zero (C leaves its stack record unset; pstk_decode writes what is read).
    pub const ZERO: Record = Record {
        flags: 0,
        capture16: 0,
        cursor: [0.0; 3],
        aim: [0.0; 3],
        steer: 0,
        view: 0,
        fov: 0.0,
        target: 0,
        count: 0,
        events: [Event { kind: 0, id: 0, value: 0 }; EVENTS_MAX],
        pick: 0,
        pick_point: [0.0; 4],
        pick_vector: [0.0; 4],
        pick_distance: 0.0,
        has_ledger: 0,
        ledger: 0,
    };
}
