//! Pilot stock view's numbers (C: pilot_stock_view/types.h): the five sites, their kinds and the packed view.

/// Player slots 1..N (pilot_inputs' PILOT_SLOTS).
pub const PILOT_SLOTS: usize = 8;
/// X4's sites the module writes (PVIEW_SITES).
pub const SITES: usize = 5;
/// The trampoline page's size (PVIEW_PAGE).
pub const PAGE: usize = 0x1000;
/// The bytes written at a site: the jump or call (PVIEW_PATCH); the rest of its first instruction is never reached.
pub const PATCH: usize = 5;
/// Bytes of one site's trampoline on the page.
pub const TRAMP: usize = 0x40;
/// A site's original bytes at most (pview_site's `original`).
pub const ORIGINAL: usize = 7;

/// A site that starts with a jump to its trampoline (PVIEW_JUMP).
pub const JUMP: u32 = 0;
/// A call re-pointed at its trampoline (PVIEW_CALL).
pub const CALL: u32 = 1;

/// PlayerController's FOV-scaled rotation coefficients (PVIEW_FOV).
pub const FOV: usize = 0;
/// The engine's cockpit factor (PVIEW_ENGINE).
pub const ENGINE: usize = 1;
/// The ship's own shape queries: the camera's external view (PVIEW_SHIP).
pub const SHIP: usize = 2;
/// The weapon's manual control: the floating-view test (PVIEW_WEAPON).
pub const WEAPON: usize = 3;
/// The missile launcher's manual control, the same test (PVIEW_MISSILE).
pub const MISSILE: usize = 4;

/// The packed view's tick bits (PVIEW_TICK_MASK: our packing, 29 bits).
pub const TICK_MASK: u64 = 0x1fff_ffff;

/// Phases a read is counted in: the frame thread simulating, the main thread, any other thread, the frame thread
/// rendering.
pub const PHASES: usize = 4;
