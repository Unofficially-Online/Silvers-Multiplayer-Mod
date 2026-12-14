//! Turret assist's numbers: the trampoline's bytes, the parents walked up to the ship, the neighbours' sizes.

/// Slots 1..N (pilot_inputs' PILOT_SLOTS).
pub const SLOTS: usize = 8;
/// Slots 1..N as the C's unsigned slot numbers compare it.
pub const SLOTS_U32: u32 = SLOTS as u32;
/// Parents from a turret up to its ship (TAST_DEPTH: turret -> its slot / group -> ... -> the ship).
pub const DEPTH: u32 = 4;
/// The page's size (TAST_PAGE).
pub const PAGE_BYTES: usize = 0x1000;
/// The int3 bytes around the trampoline.
pub const TRAMPOLINE_ROOM: u32 = 64;
/// `mov r8, rdi; jmp [rip+0]`: the turret into the rule's third argument, then the rule's address follows.
pub const TRAMPOLINE_HEAD: [u8; 9] = [0x4c, 0x8b, 0xc7, 0xff, 0x25, 0, 0, 0, 0];
/// The bytes of the call at the site.
pub const SITE_BYTES: usize = 5;
/// The page stays this far inside a rel32 of the site (the C's 0x10000 margin).
pub const REACH_MARGIN: i64 = 0x1_0000;
/// The stop reason gate.c uses for a lost site (TAST_STOP_REASON).
pub const STOP_REASON: u32 = 239;
/// gate.turret_assist_status's buffer (lua_turret_assist_status' `out[320]`).
pub const STATUS_TEXT_BYTES: usize = 320;
