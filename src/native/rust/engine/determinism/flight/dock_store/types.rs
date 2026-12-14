//! Dock store's own numbers (each a C macro or enum value of dock_store/types.h, compared with C in c_api.rs's
//! constants, unless said otherwise).

/// The gate's stop reason on a patched call that changed (DKS_STOP_REASON).
pub const STOP_REASON: u32 = 233;
/// The trampoline page's size (DKS_PAGE).
pub const PAGE: usize = 0x1000;
/// The second trampoline's offset on the page, the pad searches' (DKS_TRAMP).
pub const TRAMP: usize = 16;
/// The most parents walked from a player to its ship (DKS_DEPTH).
pub const DEPTH: u32 = 24;
/// Why a ship stays: a player is aboard (DKS_ABOARD).
pub const ABOARD: u32 = 0;
/// Why a ship stays: a player on foot stands on its pad (DKS_PAD).
pub const PAD: u32 = 1;
/// Why a ship stays: a player flew it last, in the pad searches only (DKS_LAST).
pub const LAST: u32 = 2;
/// The reasons (DKS_WHYS).
pub const WHYS: usize = 3;
/// The refusal counters per slot: slot 0 unused, then the pilot slots (DKS_SLOT_ROWS).
pub const SLOT_ROWS: usize = 9;
/// The calls of the rule (DKS_SITES, the kept table's length).
pub const SITES: usize = 9;
/// The bytes of a call: `call rel32`.
pub const CALL_BYTES: usize = 5;
/// `call rel32`.
pub const CALL_OPCODE: u8 = 0xe8;
/// The bytes of int3 laid under the trampolines (C's memset 64).
pub const TRAMP_FILL: u32 = 64;
/// The nearest a call may come to rel32's ends when the page is searched (C's 0x10000 margin).
pub const REACH_MARGIN: i64 = 0x10000;
/// The status row's slots: 1..8 (C's literal list).
pub const ROW_SLOTS: usize = 8;
/// The status row's names of the reasons, in their order.
pub const WHY_NAMES: [&str; WHYS] = ["aboard", "pad", "last"];
