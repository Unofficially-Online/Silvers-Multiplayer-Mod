//! The escort set's bound, the near page's layout and the type of X4's two owner tests.
use x4::Address;

/// At most this many escorts in this client's set (ESC_MAX).
pub const MAX_ESCORTS: usize = 16;
/// The near page's size (pilot_stock_view's PVIEW_PAGE: the pages pslot_alloc_page hands out).
pub const PAGE_BYTES: usize = 4096;
/// Where the "own property" test's stub sits on the page (ESC_REL_STUB).
pub const REL_STUB: u32 = 0;
/// Where the test's trampoline sits: X4's first instruction, then the jump back (ESC_REL_TRAMPOLINE).
pub const REL_TRAMPOLINE: u32 = 32;
/// Where the map colour's stub sits (ESC_MAP_STUB).
pub const MAP_STUB: u32 = 64;
/// The bytes of the page the session fills with int3 before writing the stubs.
pub const STUBS_BYTES: u32 = 96;
/// The map colour's calls of X4's player-property test (ESC_SITES).
pub const MAP_SITES: usize = 2;
/// The UI exports that call the "own property" test (GetRelationStatus, 3 and 4).
pub const REL_CALLERS: usize = 3;
/// The length of a call or jump with a rel32, and of the test's first instruction taken onto the trampoline.
pub const PATCH_BYTES: usize = 5;
/// The bytes of a 16-byte block: a 5-byte patch must sit inside one (the compare-and-swap's unit).
pub const BLOCK_BYTES: u32 = 16;

/// X4's owner tests as the hooks replace them: (component) -> 1 the player's own, 0 not (esc_fn).
pub type OwnTest = extern "C" fn(Address) -> u8;
