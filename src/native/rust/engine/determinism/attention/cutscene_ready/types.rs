//! The cutscene-ready numbers and the table entry (C's cutscene_ready/types.h).
use x4::Address;

/// Cutscenes kept in the table (C's CR_TABLE).
pub const TABLE: usize = 64;
/// Most list nodes walked in one pass (C's CR_LIST_MAX).
pub const LIST_MAX: u32 = 256;
/// Game seconds from first seen to the ready post: X4's own fallback (C's CR_DELAY).
pub const DELAY_SECONDS: f64 = 2.0;
/// The two site bytes as X4 has them: jne (0f 85) (C's CR_ORIGINAL).
pub const ORIGINAL: u16 = u16::from_le_bytes([0x0f, 0x85]);
/// The two site bytes patched: nop; jmp with the same rel32 (90 e9) (C's CR_PATCHED).
pub const PATCHED: u16 = u16::from_le_bytes([0x90, 0xe9]);
/// Rows kept in the ring (C's cr_rows[8]).
pub const ROWS: usize = 8;
/// Bytes of a row (C's cr_rows[][96]).
pub const ROW_BYTES: usize = 96;
/// Bytes of a row's key buffer (C's key[48]).
pub const KEY_BYTES: usize = 48;
/// A std::string's inline capacity: longer keys live behind a pointer.
pub const INLINE_CAPACITY: u64 = 15;

/// One cutscene seen on the active list (C's cr_entry). Written by the frame thread's pass.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Seen {
    /// The cutscene (NULL: a free entry).
    pub cutscene: Address,
    /// Its ID, with the pointer the key.
    pub id: i32,
    /// The game time it was first seen.
    pub first: f64,
    /// Seen in this pass.
    pub seen: u8,
    /// Its ready event is posted.
    pub posted: u8,
}

impl Seen {
    /// A free entry (C's memset).
    pub const FREE: Self = Self { cutscene: Address::NULL, id: 0, first: 0.0, seen: 0, posted: 0 };
}
