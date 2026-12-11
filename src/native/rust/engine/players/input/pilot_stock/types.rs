//! Pilot stock's own numbers and records (C: pilot_stock/types.h): the record's wire format, the kinds and
//! verdicts, and the decoded record the parts and the neighbours share.
//! The records are C's layouts (c_api `layouts`), their padding as explicit zero fields: a decoded record is
//! zeroed whole first, as C's memset does.

/// The record's version byte (PSTK_VERSION).
pub const VERSION: u8 = 5;
/// The record's head bytes before the events (PSTK_HEAD).
pub const HEAD: usize = 43;
/// Bytes of one event (PSTK_EVENT).
pub const EVENT: usize = 6;
/// Events in one record at most (PSTK_EVENTS_MAX).
pub const EVENTS_MAX: usize = 31;
/// A record's bytes at most (PSTK_BYTES_MAX = HEAD + EVENT * EVENTS_MAX).
pub const BYTES_MAX: usize = HEAD + EVENT * EVENTS_MAX;
/// This tick ended with the capturing client's SPACE context active (PSTK_FLAG_ACTIVE).
pub const FLAG_ACTIVE: u8 = 1;
/// The cursor values are X4's cursor steering outputs of this frame (PSTK_FLAG_CURSOR).
pub const FLAG_CURSOR: u8 = 2;
/// The aim point and the mouse steering flag of this frame (PSTK_FLAG_AIM).
pub const FLAG_AIM: u8 = 4;
/// The view of this frame: cockpit/floating bits, FOV factor, soft target (PSTK_FLAG_VIEW).
pub const FLAG_VIEW: u8 = 8;
/// Primary fire held (PSTK_FLAG_FIRE).
pub const FLAG_FIRE: u8 = 16;
/// Secondary fire held (PSTK_FLAG_FIRE2).
pub const FLAG_FIRE2: u8 = 32;
/// The capturing player's camera pick follows the events (PSTK_FLAG_PICK).
pub const FLAG_PICK: u8 = 64;
/// The stall mark (PSTK_FLAG_HITCH).
pub const FLAG_HITCH: u8 = 128;
/// Every bit of the flags byte (PSTK_FLAGS_KNOWN).
pub const FLAGS_KNOWN: u8 =
    FLAG_ACTIVE | FLAG_CURSOR | FLAG_AIM | FLAG_VIEW | FLAG_FIRE | FLAG_FIRE2 | FLAG_PICK | FLAG_HITCH;
/// The pick's bytes: portable ID 8, point 16, vector 16, distance 4 (PSTK_PICK).
pub const PICK: usize = 44;
/// Events of a record that carries its pick at most (PSTK_PICK_EVENTS_MAX).
pub const PICK_EVENTS_MAX: usize = (BYTES_MAX - HEAD - PICK) / EVENT;
/// The FNV-1a 64 domain of the receipt's record hashes, "PSTOCK1V" (PSTK_DOMAIN).
pub const DOMAIN: u64 = 0x5053_544f_434b_3156;
/// The ledger bit of the event count byte (pilot_early).
pub const LEDGER_BIT: u8 = 0x80;
/// pilot_aim's steering byte bit: manual aim (PAIM_STEER_MANUAL).
pub const STEER_MANUAL: u8 = 2;
/// pilot_aim's steering byte bit: aim assist (PAIM_STEER_ASSIST).
pub const STEER_ASSIST: u8 = 4;
/// Replayable state ids (PSTK_REPLAY_STATES).
pub const REPLAY_STATE_COUNT: usize = 26;
/// Replayable range ids (PSTK_REPLAY_RANGES).
pub const REPLAY_RANGE_COUNT: usize = 7;
/// X4's STOP action: a released slot's last event (PSTK_ACTION_STOP).
pub const ACTION_STOP: u16 = 0x7b;
/// The stall bound: wall milliseconds between two captures that mark a stall (PSTK_HITCH_MS).
pub const HITCH_MS: u64 = 1000;
/// The local keys the status shows (PSTK_LOCAL_KEYS).
pub const LOCAL_KEYS: usize = 8;
/// The held control settings: option bytes, input object bytes, configuration fields (PSTK_HELD).
pub const HELD: usize = 28;

/// An event's kind: X4's action (PSTK_ACTION).
pub const KIND_ACTION: u8 = 0;
/// An event's kind: X4's state (PSTK_STATE).
pub const KIND_STATE: u8 = 1;
/// An event's kind: X4's range (PSTK_RANGE).
pub const KIND_RANGE: u8 = 2;
/// An event's kind: the SPACE context edge (PSTK_SPACE).
pub const KIND_SPACE: u8 = 3;

/// A verdict: the id runs on this client only (PSTK_LOCAL).
pub const LOCAL: u32 = 0;
/// A verdict: the id rides the record (PSTK_REPLAY).
pub const REPLAY: u32 = 1;
/// A verdict: the id is refused (PSTK_REFUSE).
pub const REFUSE: u32 = 2;

/// One recorded control id (C: pstk_event): state/SPACE 0|1, range float bits, action 0 (or GET_UP's seat click).
#[repr(C)]
#[derive(Clone, Copy, Default, PartialEq, Eq)]
pub struct Event {
    /// The kind (KIND_*).
    pub kind: u8,
    /// C's padding after the kind (zero).
    pub pad: u8,
    /// X4's input id (< 512).
    pub id: u16,
    /// The value (see above).
    pub value: u32,
}

/// One tick's record, decoded (C: pstk_record), C's padding as zero fields.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Record {
    /// FLAG_* bits.
    pub flags: u8,
    /// C's padding.
    pub pad_flags: u8,
    /// The capture tick's low 16 bits.
    pub capture16: u16,
    /// X4's cursor steering outputs (FLAG_CURSOR).
    pub cursor: [f32; 3],
    /// The aim point in the ship's frame (FLAG_AIM).
    pub aim: [f32; 3],
    /// Bit 0 mouse steering, bits 1 and 2 pilot_aim's manual aim and aim assist.
    pub steer: u8,
    /// View bits: 1 cockpit, 2 floating (FLAG_VIEW).
    pub view: u8,
    /// C's padding.
    pub pad_view: [u8; 2],
    /// The FOV factor (FLAG_VIEW).
    pub fov: f32,
    /// C's padding.
    pub pad_fov: [u8; 4],
    /// The soft target's portable ID (1 unportable, 0 none).
    pub target: u64,
    /// Events used.
    pub count: u32,
    /// The events in dispatch order.
    pub events: [Event; EVENTS_MAX],
    /// C's padding.
    pub pad_events: [u8; 4],
    /// The camera pick's portable ID (FLAG_PICK).
    pub pick: u64,
    /// The pick's point.
    pub pick_point: [f32; 4],
    /// The pick's vector.
    pub pick_vector: [f32; 4],
    /// The pick's distance.
    pub pick_distance: f32,
    /// A pilot_early ledger ends the record.
    pub has_ledger: u8,
    /// C's padding.
    pub pad_ledger: [u8; 3],
    /// What the sender had replayed at the capture tick (pilot_early).
    pub ledger: u32,
    /// C's padding at the end.
    pub pad_end: [u8; 4],
}

/// Each slot's camera pick of the replayed tick (C: pstk_pick_state), C's padding as a zero field.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct PickState {
    /// The replayed tick.
    pub tick: u64,
    /// The pick's portable ID (0 none).
    pub pick: u64,
    /// The pick's point.
    pub point: [f32; 4],
    /// The pick's vector.
    pub vector: [f32; 4],
    /// The pick's distance.
    pub distance: f32,
    /// C's padding at the end.
    pub pad: [u8; 4],
}

/// One id this client's own input ran locally (C: pstk_local_key), C's padding as a zero field.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct LocalKey {
    /// The issued tick it ran at.
    pub tick: u64,
    /// X4's id.
    pub id: u16,
    /// The kind (KIND_ACTION or KIND_STATE).
    pub kind: u8,
    /// 1: scripted input (a run without people).
    pub scripted: u8,
    /// C's padding at the end.
    pub pad: [u8; 4],
}
