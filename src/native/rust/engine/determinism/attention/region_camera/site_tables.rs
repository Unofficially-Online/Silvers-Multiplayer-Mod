//! Layouts of the read-only tables shared with the C patch helpers and their synthetic image tests.
use core::ffi::CStr;

use x4::CText;

/// One RIP-relative load of a manager, the universe or the effect settings.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct LoadSite {
    /// Instruction RVA in 9.00.
    pub rva: u32,
    /// Bytes preceding the displacement.
    pub prefix: [u8; 3],
    /// Page slot selected by the load.
    pub slot: u8,
    /// Group which installs the load.
    pub group: u8,
    /// Object register for the viewpoint policy, or none.
    pub object: u8,
    /// Tail padding to match the C load table's stride.
    pub(super) pad: [u8; 2],
}

/// One direct call, with room for up to two three-byte argument moves.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CallSite {
    /// Call instruction in 9.00.
    pub rva: u32,
    /// Original callee in 9.00.
    pub target: u32,
    /// Group which redirects this call.
    pub group: u8,
    /// Register moves, zero padded to six bytes.
    pub moves: [u8; 6],
    /// Tail padding to match the C call table's stride.
    pub(super) pad: u8,
}

/// A jump saves seven original bytes and resumes at a separately named site.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct JumpSite {
    /// Instruction RVA in 9.00.
    pub rva: u32,
    /// Continuation RVA in 9.00.
    pub resume: u32,
    /// Original 9.00 bytes, translated for the active build when used.
    pub original: [u8; 7],
    /// Group which redirects the jump.
    pub group: u8,
}

/// One pinned range checked after restoring the original instructions in a copy.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pin {
    /// Beginning of the range in 9.00.
    pub rva: u32,
    /// Bytes to compare.
    pub size: u32,
    /// Group that requires this range.
    pub group: u8,
    /// Align the digest pointer as in the C pin table.
    pub(super) pad: [u8; 7],
    /// Original digest, a NUL-terminated string.
    pub sha: CText,
}

/// Keep the prefix and the policy's object register alongside the load's location.
pub const fn load(rva: u32, prefix: [u8; 3], slot: u32, group: u32, object: u32) -> LoadSite {
    LoadSite { rva, prefix, slot: slot as u8, group: group as u8, object: object as u8, pad: [0; 2] }
}

/// Carry a separate target for the sites whose generated fact only identifies the call location.
pub const fn direct(rva: u32, target: u32, group: u32, moves: [u8; 6]) -> CallSite {
    CallSite { rva, target, group: group as u8, moves, pad: 0 }
}

/// Keep the first seven bytes even when the original instruction is longer.
pub const fn jump(rva: u32, resume: u32, original: [u8; 7], group: u32) -> JumpSite {
    JumpSite { rva, resume, original, group: group as u8 }
}

/// Share the generated fact's range and digest, retaining the camera group's own order.
pub const fn pin(function: &x4::facts::Function, group: u32) -> Pin {
    Pin {
        rva: function.rva,
        size: function.size,
        group: group as u8,
        pad: [0; 7],
        sha: CText::from_c(function.sha),
    }
}

/// A named 9.00 field address in the order used by the C inventory.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FieldAddress {
    /// The short field name without its C macro prefix.
    pub name: CText,
    /// The reference build's RVA, before image translation.
    pub rva: u32,
    /// Description of the call, block or data at the address.
    pub what: CText,
}

/// Keep both strings in static storage so a C caller can retain the row.
pub const fn field(name: &'static CStr, rva: u32, what: &'static CStr) -> FieldAddress {
    FieldAddress { name: CText::of(name), rva, what: CText::of(what) }
}
