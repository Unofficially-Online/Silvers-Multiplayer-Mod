//! Writing our code and X4's three sites: the stub page near the refresh's call, its code, the create stub's unwind
//! entry, and the sites in (the census entry, the refresh's call, the create path) and out in the reverse order.
use x4::data::{avoidance_cache, gravidar};
use x4::patch::{CodePage, UnwindOp};

use super::c_api;
use super::sites_compute::{code, create_bytes, entry_bytes, reach, read_bytes};
use super::state::STATE;
use super::types::{CREATE_STUB, CREATE_STUB_BYTES, PAGE_BYTES};

/// The create stub's own frame: sub rsp,0x28 at its byte 4 (C's UNWIND_ALLOC(4, 0x28)).
const CREATE_FRAME: [UnwindOp; 1] = [UnwindOp::alloc(4, 0x28)];

/// A page near the refresh's call that every site reaches (C's gshadow_alloc_near).
pub fn page_find() -> Option<CodePage<PAGE_BYTES>> {
    CodePage::<PAGE_BYTES>::near(&avoidance_cache::site::REFRESH_UNIT_LOOKUP_SITE, |page| {
        page.address_at(0).is_some_and(reach)
    })
}

/// The page filled with int3 and our code at its start, made executable (C's gshadow_write_page).
pub fn page_write(page: CodePage<PAGE_BYTES>) -> bool {
    let want = code();
    page.write(|writer| writer.fill_int3(0, PAGE_BYTES as u32) && writer.copy(0, &want))
}

/// The create stub's unwind entry, once (C's gshadow_unwind).
pub fn unwind_add(page: CodePage<PAGE_BYTES>) -> bool {
    if STATE.unwind_added.is_set() {
        return true;
    }
    let Some(begin) = page.address_at(CREATE_STUB) else {
        return false;
    };
    if !x4::patch::add_unwind(
        c_api::image_base(),
        c"gravidar_shadow create",
        begin,
        CREATE_STUB_BYTES,
        0,
        &CREATE_FRAME,
    ) {
        return false;
    }
    STATE.unwind_added.set(true);
    true
}

/// Ours in: the census entry, the refresh's call, the create path, each undone when a later one fails; out: the
/// reverse order, stopping at the first refusal (C's gshadow_patch).
pub fn patch(ours: bool) -> bool {
    let (r0, r1) = (read_bytes(false), read_bytes(true));
    let (c0, c1) = (create_bytes(false), create_bytes(true));
    let (e0, e1) = (entry_bytes(false), entry_bytes(true));
    let lookup = gravidar::function::FIND_UNIT.rva;
    let read = avoidance_cache::site::REFRESH_UNIT_LOOKUP_SITE.rva + 1;
    let create = gravidar::proposed::site::NEW_PASSIVE_UNIT_CREATE_SITE.rva;
    if ours {
        if !c_api::cas5(lookup, &e0, &e1) {
            return false;
        }
        if !c_api::cas4(read, &r0, &r1) {
            c_api::cas5(lookup, &e1, &e0);
            return false;
        }
        if !c_api::cas8(create, &c0, &c1) {
            c_api::cas4(read, &r1, &r0);
            c_api::cas5(lookup, &e1, &e0);
            return false;
        }
        return true;
    }
    c_api::cas8(create, &c1, &c0) && c_api::cas4(read, &r1, &r0) && c_api::cas5(lookup, &e1, &e0)
}
