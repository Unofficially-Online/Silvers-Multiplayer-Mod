//! A note (the package's SREF record) and the kinds of value it holds.

/// A rotation: three rows of four floats (C's JOIN_SREF_ROT).
pub const KIND_ROTATION: u32 = 1;
/// A position: four floats (C's JOIN_SREF_POS).
pub const KIND_POSITION: u32 = 2;
/// Notes the saver's buffer holds (C's JOIN_SREF_CAP).
pub const NOTES_CAPACITY: u32 = 1 << 18;
/// Notes searched ahead for one that fits (C's JOIN_SREF_AHEAD).
pub const AHEAD: u32 = 16;
/// Bytes of a rotation.
pub const ROTATION_BYTES: usize = 48;
/// Bytes of a position.
pub const POSITION_BYTES: usize = 16;

/// One value a <ref> writer was given, in the save's order (C's join_sref_rec, a package record).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct SrefRecord {
    /// KIND_ROTATION or KIND_POSITION.
    pub kind: u32,
    /// Zero.
    pub pad: u32,
    /// The value's bytes (a position's in the first 16, the rest zero).
    pub value: [u8; ROTATION_BYTES],
}
x4::plain_struct!(SrefRecord { kind, pad, value });

impl SrefRecord {
    /// A record of zeros (C's memset).
    pub const ZERO: Self = Self { kind: 0, pad: 0, value: [0; ROTATION_BYTES] };
}

/// The bytes a value of this kind has (C's join_sref_bytes).
pub fn value_bytes(kind: u32) -> usize {
    if kind == KIND_ROTATION { ROTATION_BYTES } else { POSITION_BYTES }
}
