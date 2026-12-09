//! Faction present's own numbers: the entries' places on pilot_slots' near page, the head sizes, the limits.

/// The near page's size (pilot_stock_view's PVIEW_PAGE: pilot_slots' page).
pub const PAGE_BYTES: usize = 4096;
/// The "known to" entry's jump to its wrapper (FPRES_KNOWN_STUB).
pub const KNOWN_STUB: u32 = 0x580;
/// Its trampoline: the test for all, its short jump as a near one, then on (FPRES_KNOWN_TRAMPOLINE).
pub const KNOWN_TRAMPOLINE: u32 = 0x5e0;
/// The "info unlocked" entry's jump to its wrapper (FPRES_INFO_STUB).
pub const INFO_STUB: u32 = 0x5a0;
/// Its trampoline: the first two instructions, then on (FPRES_INFO_TRAMPOLINE).
pub const INFO_TRAMPOLINE: u32 = 0x5c0;
/// The character lookup's jump to its wrapper (FPRES_CAST_STUB).
pub const CAST_STUB: u32 = 0x600;
/// Its trampoline: the first instruction, then on (FPRES_CAST_TRAMPOLINE).
pub const CAST_TRAMPOLINE: u32 = 0x620;
/// The bytes the entry jump replaces (a `jmp rel32`).
pub const JUMP_BYTES: usize = 5;
/// The bytes of the "known to" and "info" heads as studied (two instructions).
pub const LONG_HEAD_BYTES: usize = 6;
/// The bytes of the "known to" head the trampoline copies before its rewritten jump (`cmp byte [rcx+0x72],0`).
pub const KNOWN_TEST_BYTES: usize = 4;
/// The bytes of the rewritten jump: `jne rel32`.
pub const NEAR_JNE_BYTES: usize = 6;
/// The most bytes one pin of the lookup compares.
pub const PIN_BYTES: usize = 9;
/// The last slot (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const LAST_SLOT: u32 = 8;
/// Our limit on the tree walk's depth (FPRES_DEPTH).
pub const TREE_DEPTH: u32 = 64;
/// Below this an X4 string keeps its text inline (its capacity is 15).
pub const SHORT_TEXT: u64 = 16;
/// The id prefix of this session's pool factions (x4lan_player<k>).
pub const POOL_PREFIX: &[u8] = b"x4lan_player";
/// The faction X4's UI asks for by name.
pub const PLAYER_ID: &[u8] = b"player";
/// Our limit on the walk up from a discovering ship to its cluster.
pub const DISCOVER_DEPTH: u32 = 16;
