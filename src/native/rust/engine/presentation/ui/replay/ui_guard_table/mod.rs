//! The UI calls in the order used by the guard, its claims and its status rows.
use x4::state::CText;

mod table;

pub use table::ENTRIES;

/// One stock UI call, with the same layout as a replacement uiguard_entry supplied by C.
#[repr(C)]
pub struct Entry {
    /// Export or Lua global name.
    pub name: CText,
    /// Entry point in the original build.
    pub rva: u32,
    /// FFI export or Lua function.
    pub kind: u8,
    /// Group index in the guard's selection mask.
    pub group: u8,
    /// Replay families covering the call.
    pub covered: u16,
    /// Result kind when the call is refused.
    pub ret: u8,
    /// Byte size of a refused record result.
    pub size: u8,
    /// String fields of a refused record result.
    pub strings: u8,
    /// Check-only argument index, or -1 when absent.
    pub checkonly: i8,
    /// Number of original bytes the guard checks.
    pub prefix: u8,
    /// Target of a tail jump.
    pub tail: u32,
    /// Original prefix, zero padded to the C array size.
    pub bytes: [u8; 16],
    /// RIP-relative displacement offsets.
    pub rip: [u8; 2],
    /// Offset of a conditional jump in the prefix.
    pub jcc_at: u8,
    /// Length of that conditional jump.
    pub jcc_len: u8,
    /// Target of that conditional jump.
    pub jcc_target: u32,
    /// Length of the pinned range.
    pub pin: u32,
    /// SHA-256 of that range as hex digits.
    pub sha: CText,
}
