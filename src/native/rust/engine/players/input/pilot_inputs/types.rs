//! The in-memory record has a different field order and alignment from the little-endian wire record.
use x4::{Address, CText};

/// Domain separator for the pilot receipt.
pub const DOMAIN: u64 = 0x5049_4c4f_5431_5631;
/// Network staging ring length in ticks.
pub const RING: u64 = 64;
/// Local capture ring capacity in records.
pub const LOCAL_RING: usize = 32;
/// Deterministic scripted proposals.
pub const SCRIPT: u32 = 1;
/// Proposals received from the session wire.
pub const WIRE: u32 = 2;
/// Minimum wire delay before early capture adjustments.
pub const DELAY_MIN: u32 = 2;
/// Maximum permitted proposal delay in ticks.
pub const DELAY_MAX: u32 = 30;
/// Ticks of control suppression before the first proposal.
pub const SUPPRESS_LEAD: u64 = 3;
/// Largest tick allowed in a pilot window.
pub const TICK_MAX: u64 = 8_388_607;
/// Maximum number of pilots in the session.
pub const SLOTS: u32 = 8;
/// Minimum advance notice for a handover, in ticks.
pub const HANDOVER_LEAD: u64 = 3;
/// Length of one encoded pilot record in bytes.
pub const BYTES: usize = 28;
/// Wire record version accepted by the gate.
pub const VERSION: u8 = 1;
/// Flight assist is active.
pub const ASSIST: u8 = 1;
/// A boost request is present.
pub const BOOST: u8 = 2;
/// A travel drive request is present.
pub const TRAVEL: u8 = 4;
/// The target exists but lacks a saved identity.
pub const UNMAPPED: u8 = 8;
/// Mask of all permitted mode bits.
pub const KNOWN: u8 = 31;

/// A complete record as staged in the local and network rings.
pub type Packet = [u8; BYTES];
/// The record length the generated C record typedefs are written with (BYTES).
const RECORD_LEN: usize = BYTES;
/// The slot count the generated C record typedefs are written with (SLOTS, checked below).
const RECORD_SLOTS: usize = 8;
const _: () = assert!(RECORD_SLOTS == SLOTS as usize);

/// The gate's pilot_record. Clear the bytes before the final aligned ID whenever C clears the record.
#[derive(Clone, Copy, Default)]
#[repr(C)]
pub struct Record {
    /// Flight and target flags.
    pub mode: u8,
    /// Trigger bits sampled for this capture.
    pub buttons: u8,
    /// Low sixteen bits of the capture tick.
    pub capture16: u16,
    /// Q15 translation, rotation and throttle.
    pub q: [i16; 7],
    /// Cleared bytes before the aligned target field.
    pub pad: [u8; 6],
    /// Saved identity of the selected target.
    pub target: u64,
}

/// A slot as the frame thread resolves it and the pathing workers read it (the gate's pilot_slot).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct PilotSlot {
    /// The saved ship the slot names.
    pub saved: u64,
    /// Its runtime ID this pass.
    pub runtime: u64,
    /// The ship, its pilot agent and its flight solver (null: none this pass).
    pub object: Address,
    /// The pilot agent.
    pub agent: Address,
    /// The flight solver.
    pub solver: Address,
    /// The record this pass applies.
    pub record: Record,
    /// Resolved once.
    pub resolved: u32,
    /// Driven this pass.
    pub driving: u32,
    /// The slot's player object is present.
    pub player: u32,
    /// The saved ID was reversed to a runtime ID.
    pub reversed: u32,
    /// Seen at least once.
    pub seen: u32,
    /// No ship now.
    pub dead: u32,
    /// A ship built after a death.
    pub renewed: u32,
    /// A stock slot's hull without a flight of its own when first resolved.
    pub bare: u32,
    /// Where the last resolve stopped ("-": resolved).
    pub why: CText,
    /// What the bare hull lacked.
    pub bare_why: CText,
    /// This pass's registry answer for the runtime ID.
    pub found: Address,
    /// Records applied, per half (Interlocked by the workers).
    pub applied: [i64; 2],
}

impl PilotSlot {
    /// A slot nobody has armed.
    pub const EMPTY: Self = Self {
        saved: 0,
        runtime: 0,
        object: Address::NULL,
        agent: Address::NULL,
        solver: Address::NULL,
        record: Record::ZERO,
        resolved: 0,
        driving: 0,
        player: 0,
        reversed: 0,
        seen: 0,
        dead: 0,
        renewed: 0,
        bare: 0,
        why: CText::NULL,
        bare_why: CText::NULL,
        found: Address::NULL,
        applied: [0; 2],
    };
}

/// One tick's records from the wire (the gate's pilot_staged).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct PilotStaged {
    /// The apply tick.
    pub tick: u64,
    /// Bit s: slot s+1's record is here.
    pub present: u32,
    /// The records, per slot.
    pub bytes: [[u8; RECORD_LEN]; RECORD_SLOTS],
}

impl PilotStaged {
    /// An unused ring entry.
    pub const EMPTY: Self = Self { tick: 0, present: 0, bytes: [[0; BYTES]; SLOTS as usize] };
}

/// One of this client's own proposals (the gate's pilot_local).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct PilotLocal {
    /// Its capture tick.
    pub capture: u64,
    /// Its apply tick.
    pub apply: u64,
    /// The entry holds a proposal.
    pub used: u32,
    /// The record.
    pub bytes: [u8; RECORD_LEN],
}

impl PilotLocal {
    /// An unused ring entry.
    pub const EMPTY: Self = Self { capture: 0, apply: 0, used: 0, bytes: [0; BYTES] };
}

impl Record {
    /// A cleared record.
    pub const ZERO: Self = Self { mode: 0, buttons: 0, capture16: 0, q: [0; 7], pad: [0; 6], target: 0 };
}
