//! Foot people's own sizes: the near page, the stub, the patched bytes, the slots.

/// The near page's size (pilot_stock_view's PVIEW_PAGE: the pages pslot_alloc_page hands out).
pub const PAGE_BYTES: usize = 4096;
/// The stub's bytes (PFPPL_STUB_SIZE).
pub const STUB_BYTES: usize = 16;
/// X4's five bytes after the test (`sete al; test al,al`) and the call that replaces them.
pub const SITE_BYTES: usize = 5;
/// The last slot (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const LAST_SLOT: u32 = 8;
