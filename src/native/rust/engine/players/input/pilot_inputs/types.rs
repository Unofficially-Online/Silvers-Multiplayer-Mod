//! The in-memory record has a different field order and alignment from the little-endian wire record.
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
