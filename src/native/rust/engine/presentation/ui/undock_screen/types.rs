//! Our numbers of the undock screen: the event sites a raise comes from and the room on the slots' page.

/// A raise from anywhere else (UDSCR_OTHER).
pub const SITE_OTHER: u32 = 0;
/// The raise of 'playerUndock' in UndockPlayerShip's core (UDSCR_UNDOCK).
pub const SITE_UNDOCK: u32 = 1;
/// The raise of 'playerUndocked' at the undock's end (UDSCR_UNDOCKED).
pub const SITE_UNDOCKED: u32 = 2;
/// The raise of 'playerGetUp' at the stand-up (UDSCR_GETUP).
pub const SITE_GETUP: u32 = 3;
/// The site kinds (UDSCR_SITES).
pub const SITES: usize = 4;
/// The game plan's handlers: sits, on foot, stands up (entries 1..3 of the UI controller's second vtable).
pub const PLANS: usize = 3;
/// The slots' near page (PVIEW_PAGE).
pub const PAGE: usize = 0x1000;
/// Where the raise's stub sits on the slots' page (UDSCR_STUB).
pub const STUB: u32 = 0xa40;
/// Where the raise's trampoline sits on the slots' page (UDSCR_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 0xa60;
/// The bytes of the raise's first instruction, `mov [rsp+8],rbx` (sizeof udscr_head).
pub const HEAD: usize = 5;
/// The bytes of a status row's buffer of the Lua surface.
pub const ROW: usize = 320;
/// The opcode of `call rel32`.
pub const CALL_OPCODE: u8 = 0xe8;
