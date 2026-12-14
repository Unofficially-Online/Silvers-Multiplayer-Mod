//! Our numbers of order drag: where the stub and the trampoline sit on the module's near page.

/// The near page's size (pilot_stock_view's PVIEW_PAGE).
pub const PAGE: usize = 0x1000;
/// The stub's place on the page: the jump to our hook (ODRAG_STUB).
pub const STUB: u32 = 0x00;
/// The trampoline's place: X4's first instruction, then the jump behind it (ODRAG_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 0x20;
/// The bytes the arming fills with int3 before writing.
pub const WRITTEN: u32 = 0x40;
/// The bytes the entry's jump replaces (X4's `mov [rsp+0x20],r9`).
pub const ENTRY_BYTES: usize = 5;
