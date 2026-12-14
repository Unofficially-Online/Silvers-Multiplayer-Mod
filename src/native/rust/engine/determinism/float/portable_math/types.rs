//! Portable math's own numbers (each a C macro of portable_math/types.h, compared with C in c_api.rs's
//! constants).

/// The gate's stop reason on a changed entry or stub page (PMATH_STOP_REASON).
pub const STOP_REASON: u32 = 156;
/// The 9.00 RVA the stub page is searched around: the middle of X4's CRT math (PMATH_PAGE_ANCHOR).
pub const PAGE_ANCHOR: u32 = 0x1a0_0000;
/// The entries replaced (PMATH_COUNT: the rows of the kept C site table).
pub const COUNT: usize = 29;
/// One stub's room on the page (PMATH_STUB).
pub const STUB: usize = 16;
/// The stub page's size.
pub const PAGE: usize = 0x1000;
/// The bytes of an entry's jump.
pub const JUMP_BYTES: usize = 5;
/// `jmp rel32`.
pub const JUMP_OPCODE: u8 = 0xe9;
/// `int3`, the stub page's filler.
pub const INT3: u8 = 0xcc;
/// A stub's `jmp [rip+0]`, its target's eight bytes after it.
pub const STUB_JUMP: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
/// The most bytes of an entry function the pin check copies (C's static copy of 0x2000).
pub const PIN_COPY: usize = 0x2000;
/// The reach a page keeps from the end of rel32's range (C's `INT32_MIN + 0x2000`, `INT32_MAX - 0x2000`).
pub const REACH_MARGIN: i64 = 0x2000;
/// The tries of one switch before it gives up busy.
pub const SWITCH_ATTEMPTS: u32 = 200;
