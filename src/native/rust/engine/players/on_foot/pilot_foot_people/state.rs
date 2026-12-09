//! What foot people keeps: its near page with the stub and the site's call as written (UI thread at arming and
//! restore). The installed flag, the cell and its counter are pilot_foot_body's (its status row prints them).
use x4::Cell;
use x4::patch::CodePage;

use super::types::{PAGE_BYTES, SITE_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The page that holds the stub, None before the first install; never freed (a thread may be in it).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The site's call to the stub as written (the restore compares it).
    pub patched: Cell<[u8; SITE_BYTES]>,
}

/// The one state.
pub static STATE: State = State { page: Cell::new(None), patched: Cell::new([0; SITE_BYTES]) };
