//! Decimal's own numbers (each a C macro of decimal/types.h compared with C in c_api.rs's constants, unless said
//! otherwise).

/// The gate's stop reason on a changed entry or stub (PDEC_STOP_REASON).
pub const STOP_REASON: u32 = 159;
/// The readers replaced: the 64-bit one, then the 32-bit one (PDEC_COUNT).
pub const COUNT: usize = 2;
/// The bytes of an entry that hold our `jmp rel32` (C's literal 5).
pub const JUMP_BYTES: usize = 5;
/// `jmp rel32`.
pub const JUMP_OPCODE: u8 = 0xe9;
/// One stub's room on the page: stub i starts at 16 i (C's literal 16).
pub const STUB: usize = 16;
/// `jmp [rip+0]`, the stub's first six bytes; the target's eight follow.
pub const STUB_HEAD: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
/// `int3`, the filler after a stub and over the page.
pub const INT3: u8 = 0xcc;
/// The stub page's size (C's literal 0x1000).
pub const PAGE: usize = 0x1000;
/// The pins' copy of a reader's bytes (C's `static unsigned char copy[0x500]`).
pub const PIN_COPY: usize = 0x500;
/// The nearest the page may come to rel32's lower end, from the first entry (C's INT32_MIN / 2).
pub const REACH_LOW: i64 = (i32::MIN / 2) as i64;
/// The nearest the page may come to rel32's upper end (C's INT32_MAX / 2).
pub const REACH_HIGH: i64 = (i32::MAX / 2) as i64;
/// The tries of one switch before it gives up busy.
pub const SWITCH_ATTEMPTS: u32 = 200;
