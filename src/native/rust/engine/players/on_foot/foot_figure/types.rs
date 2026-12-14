//! Foot figure's own sizes: the near page, the pick sites and their stubs (C: PVIEW_PAGE, FFIG_PICK_SITES,
//! FFIG_PICK_STUB), and the four pick sites as facts.
use x4::data::presentation::proposed;
use x4::facts::{Function, Site};

/// The near page's size (pilot_stock_view's PVIEW_PAGE: the pages pslot_alloc_page hands out).
pub const PAGE_BYTES: usize = 4096;
/// The crosshair's pick casts whose exclude store is patched (FFIG_PICK_SITES).
pub const PICK_SITES: usize = 4;
/// The bytes of one site's stub on the figure's page, 108 used (FFIG_PICK_STUB).
pub const PICK_STUB: u32 = 0x80;
/// The bytes of X4's exclude store at a site and of the jump that replaces it.
pub const STORE_BYTES: usize = 5;

/// One pick of the crosshair: its cast call, the call with the bytes before it as pinned, and the exclude store.
pub struct PickSite {
    /// The cast call (the RVA a refused pin names).
    pub cast: &'static Function,
    /// The call with the 0x38 bytes before it (the C's pin: its RVA, size and SHA).
    pub span: &'static Function,
    /// The store of the exclude argument (`mov [rsp+0x48],reg`), patched into a jump to the stub.
    pub store: &'static Site,
}

/// The four picks (C: ffig_pick_sites): the hover pick, its retry, the click's pick, its retry.
pub const PICKS: [PickSite; PICK_SITES] = [
    PickSite {
        cast: &proposed::pin::HOVER_PICK_CAST,
        span: &proposed::pin::HOVER_PICK_CAST_SPAN,
        store: &proposed::site::HOVER_PICK_EXCLUDE_STORE,
    },
    PickSite {
        cast: &proposed::pin::HOVER_PICK_RETRY_CAST,
        span: &proposed::pin::HOVER_PICK_RETRY_CAST_SPAN,
        store: &proposed::site::HOVER_PICK_RETRY_EXCLUDE_STORE,
    },
    PickSite {
        cast: &proposed::pin::CLICK_PICK_CAST,
        span: &proposed::pin::CLICK_PICK_CAST_SPAN,
        store: &proposed::site::CLICK_PICK_EXCLUDE_STORE,
    },
    PickSite {
        cast: &proposed::pin::CLICK_PICK_RETRY_CAST,
        span: &proposed::pin::CLICK_PICK_RETRY_CAST_SPAN,
        store: &proposed::site::CLICK_PICK_RETRY_EXCLUDE_STORE,
    },
];
