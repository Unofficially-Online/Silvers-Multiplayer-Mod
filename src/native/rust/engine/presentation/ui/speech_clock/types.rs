//! X4's four instructions that read or write the unpaused clock, and the value the clock starts at.
use x4::data::{entity_speak_data, frame};

/// The clock's value right before tick 1's frame (2^16 seconds: every client's boot time is below it).
pub const CLOCK_START: f64 = 65536.0;

/// The pinned access sites.
pub const SITES: u32 = 4;

/// Bytes of one site that are compared: the opcode; the 32-bit displacement after it names the clock.
pub const OPCODE_BYTES: usize = 4;

/// Bytes of one site's instruction (opcode and displacement): the displacement counts from its end.
pub const INSTRUCTION_BYTES: u32 = 8;

/// One instruction that reaches the clock: its 9.00 RVA and its opcode bytes.
#[derive(Clone, Copy)]
pub struct Site {
    /// The instruction's 9.00 RVA.
    pub rva: u32,
    /// Its first four bytes: `movsd xmm6,[rip+d]`, `movsd xmm0,[rip+d]` or `movsd [rip+d],xmm0`.
    pub opcode: [u8; OPCODE_BYTES],
}

/// x86's `movsd xmm6, [rip+d]`.
const MOVSD_LOAD_XMM6: [u8; OPCODE_BYTES] = [0xf2, 0x0f, 0x10, 0x35];
/// x86's `movsd xmm0, [rip+d]`.
const MOVSD_LOAD_XMM0: [u8; OPCODE_BYTES] = [0xf2, 0x0f, 0x10, 0x05];
/// x86's `movsd [rip+d], xmm0`.
const MOVSD_STORE_XMM0: [u8; OPCODE_BYTES] = [0xf2, 0x0f, 0x11, 0x05];

/// The four sites in C's order (sclock_site / sclock_code): the speech line's start, the speech ticker, and the
/// frame tick's load and store of the advanced clock.
pub const CLOCK_SITES: [Site; SITES as usize] = [
    Site {
        rva: entity_speak_data::proposed::site::SPEAK_NEXT_LINE_CLOCK_READ_SITE.rva,
        opcode: MOVSD_LOAD_XMM6,
    },
    Site { rva: entity_speak_data::proposed::site::TICK_CLOCK_READ_SITE.rva, opcode: MOVSD_LOAD_XMM6 },
    Site { rva: frame::proposed::site::TICK_UNPAUSED_CLOCK_READ_SITE.rva, opcode: MOVSD_LOAD_XMM0 },
    Site { rva: frame::proposed::site::TICK_UNPAUSED_CLOCK_WRITE_SITE.rva, opcode: MOVSD_STORE_XMM0 },
];
