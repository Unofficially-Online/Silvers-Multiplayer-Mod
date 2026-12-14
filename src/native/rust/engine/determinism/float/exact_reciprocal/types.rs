//! Exact reciprocal's own numbers (each a C macro of exact_reciprocal/types.h, of the generated window table or of
//! the shared emitter, compared with C in c_api.rs's constants, unless said otherwise).

/// The gate's stop reason on a changed window or region (XRCP_STOP_REASON).
pub const STOP_REASON: u32 = 157;
/// The stack bytes a trampoline steps below rsp before it spills: no red zone on Windows (XRCP_DROP).
pub const DROP: u32 = 16;
/// The 9.00 RVA the region is searched around: the middle of X4's code (XRCP_PAGE_ANCHOR).
pub const PAGE_ANCHOR: u32 = 0xd0_0000;
/// The windows of the generated table (XRCP_WINDOWS).
pub const WINDOWS: usize = super::super::exact_reciprocal_sites::WINDOWS.len();
/// The instructions rewritten in them, for the row (XRCP_REWRITTEN).
pub const REWRITTEN: u32 = super::super::exact_reciprocal_sites::REWRITTEN;
/// The most bytes of one window (XRCP_MAX_WINDOW).
pub const MAX_WINDOW: usize = 24;
/// The region's offset of the first trampoline: the emitter's constants come first (XRCP_CONSTANTS).
pub const CONSTANTS: usize = 64;
/// One trampoline's room in the region (XRCP_SLOT).
pub const SLOT: usize = 128;
/// The bytes of the emitter's constants at the region's start (sizeof xrcp_constants; types.h asserts 32).
pub const CONSTANT_BYTES: usize = 32;
/// The region's size: the constants and every slot, rounded up to 64 KiB (C's xrcp_build).
pub const REGION: usize = (CONSTANTS + WINDOWS * SLOT + 0xffff) & !0xffff;
/// The fewest bytes of a window: its `jmp rel32`.
pub const JUMP_BYTES: usize = 5;
/// `jmp rel32`.
pub const JUMP_OPCODE: u8 = 0xe9;
/// `int3`, the filler after a window's jump and in the region.
pub const INT3: u8 = 0xcc;
/// The 9.00 RVA of the image's end (C's literal `X4P(0x6fa9000)`; no macro): past it is not X4's code.
pub const IMAGE_END: u32 = 0x6fa_9000;
/// The nearest the region may come to rel32's lower end, from the first and the last window (C's INT32_MIN / 2).
pub const REACH_LOW: i64 = (i32::MIN / 2) as i64;
/// The nearest the region may come to rel32's upper end (C's INT32_MAX / 2).
pub const REACH_HIGH: i64 = (i32::MAX / 2) as i64;
/// The tries of one switch before it gives up busy.
pub const SWITCH_ATTEMPTS: u32 = 200;
