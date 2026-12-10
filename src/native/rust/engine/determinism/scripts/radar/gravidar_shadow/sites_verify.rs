//! Checking our code and X4's: what the three sites hold, the page's code, the pinned functions the copies stand on
//! and the active unit's slot 2, and ownership (every gate tick).
use x4::data::{active_gravidar_unit, avoidance_cache, gravidar, stub};

use super::c_api;
use super::sites_compute::{
    code, create_bytes, create_site, entry_bytes, lookup, reach, read_bytes, read_site,
};
use super::state::STATE;
use super::types::RETURN_TRUE_BYTES;

/// The opcode of `call rel32` at the refresh's site.
const CALL_OPCODE: u8 = 0xe8;

/// What the three sites hold.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Sites {
    /// X4's bytes at all three.
    X4,
    /// Ours at all three.
    Ours,
    /// Anything else.
    Foreign,
}

impl Sites {
    /// C's answer: 0 X4's, 1 ours, -1 anything else.
    pub fn to_c(self) -> i32 {
        match self {
            Self::X4 => 0,
            Self::Ours => 1,
            Self::Foreign => -1,
        }
    }
}

/// The three sites read raw, as X4 runs them (C's gshadow_sites_state).
pub fn sites_state() -> Sites {
    let r = read_site().load_plain::<[u8; 5]>();
    let c = create_site().load_plain::<[u8; 8]>();
    let e = lookup().load_plain::<[u8; 5]>();
    if r[0] != CALL_OPCODE {
        return Sites::Foreign;
    }
    if r[1..] == read_bytes(false) && c == create_bytes(false) && e == entry_bytes(false) {
        return Sites::X4;
    }
    match STATE.page.get().and_then(|page| page.address_at(0)) {
        Some(page) if reach(page) => {}
        _ => return Sites::Foreign,
    }
    if r[1..] == read_bytes(true) && c == create_bytes(true) && e == entry_bytes(true) {
        Sites::Ours
    } else {
        Sites::Foreign
    }
}

/// The page holds our code (C's gshadow_page_ok).
pub fn page_ok() -> bool {
    let Some(page) = STATE.page.get() else {
        return false;
    };
    page.holds(0, &code())
}

/// The code the copies stand on: the refresh, its contacts copy, the lookup, the maker, the list apply, and the
/// scan with its list apply (gwide_pinned); Run, PublishResults and slot 7: the Gravidar install (C's gshadow_pinned).
pub fn pinned() -> bool {
    x4::pin_ok(&avoidance_cache::proposed::pin::REFRESH_WHOLE)
        && x4::pin_ok(&active_gravidar_unit::proposed::pin::COPY_CONTACTS_WHOLE)
        && x4::pin_ok(&gravidar::function::FIND_UNIT)
        && x4::pin_ok(&gravidar::proposed::function::NEW_PASSIVE_UNIT)
        && x4::pin_ok(&gravidar::proposed::pin::APPLY_LIST_WHOLE)
        && c_api::wide_pinned()
}

/// The active unit's slot 2, what the refresh calls on the stand-in: X4's `mov al,1; ret` (C's gshadow_vtable_ok).
pub fn vtable_ok() -> bool {
    let vtable = x4::image::address(active_gravidar_unit::global::VTABLE.rva);
    let slot2 = vtable.offset(active_gravidar_unit::slot::IS_ACTIVE.offset()).load_plain::<x4::Address>();
    slot2 == x4::image::address(stub::rva::RETURN_TRUE) && slot2.load_plain::<[u8; 3]>() == RETURN_TRUE_BYTES
}

/// Not installed, or the three sites ours and the page's code intact (C's gshadow_owned; core/gate.c every tick).
pub fn owned() -> bool {
    !STATE.installed.is_set() || (sites_state() == Sites::Ours && page_ok())
}
