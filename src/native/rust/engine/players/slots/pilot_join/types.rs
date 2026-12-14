//! Pilot join's sizes, the neighbours' numbers it uses (compared with C at the test program's start through
//! c_api.rs `constants`), and the records: a slot's received IDs and the two ring entry types it copies whole.

/// Slots 1..N (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const SLOTS: usize = 8;
/// Entries of each slot's stock ring (pilot_stock's PSTK_RING).
pub const STOCK_RING_ENTRIES: usize = 64;
/// Entries of the pilot ring (pilot_inputs' PILOT_RING).
pub const PILOT_RING_ENTRIES: usize = 64;
/// A seat's store at most (virtual_players' VPL_BLOCK_MAX).
pub const BLOCK_MAX_BYTES: usize = 0x600;
/// The steps that build P_k (pilot_slots' PJOIN_STEPS: construct, seat, connect).
pub const STEPS: usize = 3;
/// The construct step's index (pilot_slots' PJOIN_CONSTRUCT).
pub const STEP_CONSTRUCT: usize = 0;
/// The seat step's index (pilot_slots' PJOIN_SEAT).
pub const STEP_SEAT: usize = 1;
/// Slot 1 at a secondary post (pilot_foot's PFOOT_POST).
pub const FOOT_AT_POST: u32 = 4;
/// Slot 1 walking (pilot_foot's PFOOT_WALKING).
pub const FOOT_WALKING: u32 = 2;
/// A stock ring entry's bytes at most (pilot_stock's PSTK_BYTES_MAX).
pub const STOCK_BYTES_MAX: usize = 229;
/// A pilot record's bytes (pilot_inputs' PILOT_RECORD_BYTES).
pub const RECORD_BYTES: usize = 28;
/// The IDs a slot's line lists at most (PJOIN_IDS_MAX, types.h).
pub const IDS_MAX: usize = 32;
/// A created identity's mark bit (world_created's CREATED_BIT).
pub const CREATED_MARK: u64 = 0x8000_0000_0000_0000;
/// Runtime IDs in set mode (runtime_ids' RID_SET).
pub const RUNTIME_IDS_SET: i32 = 2;
/// The controller words carried per slot (PJOIN_PCTL_WORDS, types.h's table of offsets).
pub const PCTL_WORDS: usize = 102;
/// The bytes of each controller snapshot around the resume (PJOIN_SNAP; words.h, not C-visible in a Rust build).
pub const SNAP_BYTES: usize = 0x800;
/// The bytes of one gate.pilot_dump answer (lua_pilot_dump's `bytes[256]`).
pub const DUMP_BYTES: usize = 256;
/// gate.pilot_dump's offset at most (ours: a diagnostic limit).
pub const DUMP_OFFSET_MAX: f64 = 32768.0;
/// The bytes of one slot's seat flags (pjoin_seat_flags[k]).
pub const SEAT_FLAG_BYTES: usize = 16;
/// The P_k words carried per slot (pjoin_pk_offsets).
pub const PK_WORDS: usize = 3;
/// The stock scalars (pjoin_stock_scalars).
pub const STOCK_SCALARS: usize = 16;
/// The pilot_players line's buffer on the joiner (pjoin_resume's `players[4096]`).
pub const PLAYERS_LINE_BYTES: usize = 4096;
/// The pilot_state text's buffer (pjoin_state_text, lua_pilot_join_state's out: 1 << 18).
pub const STATE_TEXT_BYTES: usize = 1 << 18;
/// lua_pilot_players_state's out buffer.
pub const PLAYERS_TEXT_BYTES: usize = 8192;
/// lua_pilot_join_status's out buffer.
pub const STATUS_TEXT_BYTES: usize = 160;
/// pjoin_why_text's size.
pub const WHY_TEXT_BYTES: usize = 192;

/// A slot's player and seat as pilot_players lists them (C: pjoin_slot_rx).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SlotReceived {
    /// IDs listed.
    pub n: u32,
    /// 1 when the slot's line was parsed whole.
    pub listed: u32,
    /// Each step's [first, end) runtime ID slots.
    pub range: [[u32; 2]; STEPS],
    /// The runtime IDs in allocation order.
    pub ids: [u64; IDS_MAX],
    /// Each ID's created identity (0 none).
    pub created: [u64; IDS_MAX],
    /// Each created identity's tick.
    pub tick: [u32; IDS_MAX],
}

impl SlotReceived {
    /// All zero (C's memset).
    pub const ZERO: Self = Self {
        n: 0,
        listed: 0,
        range: [[0; 2]; STEPS],
        ids: [0; IDS_MAX],
        created: [0; IDS_MAX],
        tick: [0; IDS_MAX],
    };
}

/// One stock ring entry (C: pilot_stock's pstk_staged), copied whole incl. its tail padding (the hex text carries
/// every byte).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct StockStaged {
    /// The apply tick.
    pub tick: u64,
    /// Bytes used.
    pub length: u32,
    /// 1 when the entry holds a record.
    pub present: u32,
    /// The record.
    pub bytes: [u8; STOCK_BYTES_MAX],
    /// C's tail padding.
    pub pad: [u8; 3],
}

impl StockStaged {
    /// All zero (C's memset).
    pub const ZERO: Self = Self { tick: 0, length: 0, present: 0, bytes: [0; STOCK_BYTES_MAX], pad: [0; 3] };
}

/// One pilot ring entry (C: pilot_inputs' pilot_staged), copied whole incl. its tail padding.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PilotStaged {
    /// The apply tick.
    pub tick: u64,
    /// 1 when the entry holds records.
    pub present: u32,
    /// Each slot's record.
    pub bytes: [[u8; RECORD_BYTES]; SLOTS],
    /// C's tail padding.
    pub pad: u32,
}

impl PilotStaged {
    /// All zero (C's memset).
    pub const ZERO: Self = Self { tick: 0, present: 0, bytes: [[0; RECORD_BYTES]; SLOTS], pad: 0 };
}

/// The blobs of pilot_state in their fixed order (C: pjoin_blobs' names).
pub const BLOB_NAMES: [&str; 15] = [
    "stock",
    "frames",
    "held_states",
    "held_ranges",
    "fire_tick",
    "fire_on",
    "fire2_on",
    "aim",
    "cursor",
    "view_state",
    "view_target",
    "view_tick",
    "seat_flags",
    "pk_fields",
    "pctl",
];
/// How many blobs (PJOIN_BLOBS).
pub const BLOBS: usize = BLOB_NAMES.len();
/// The first blob that is a neighbour's table (frames); stock is ours.
pub const BLOB_FIRST_NEIGHBOUR: usize = 1;
/// The last blob that is a neighbour's table (view_tick); seat_flags, pk_fields and pctl are ours.
pub const BLOB_LAST_NEIGHBOUR: usize = 11;
/// The seat flags blob (ours).
pub const BLOB_SEAT_FLAGS: usize = 12;
/// The P_k words blob (ours).
pub const BLOB_PK_FIELDS: usize = 13;
/// The controller words blob (ours).
pub const BLOB_PCTL: usize = 14;
