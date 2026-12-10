//! X4's own refresh of a place (a sector or highway), as its map asks for it, run at the apply tick on every client.
use core::sync::atomic::Ordering::SeqCst;

use x4::Address;
use x4::guard::{self, Filter};

use super::c_api;
use super::state::STATE;

/// The place's object when it is here and is a sector or a highway; NULL otherwise (mfresh_resolve).
pub fn resolve(runtime: u64) -> Address {
    let object = if runtime != 0 {
        match c_api::object_test(runtime) {
            Some(object) => object,
            None => c_api::join_object(runtime),
        }
    } else {
        Address::NULL
    };
    if !object.is_null() && c_api::map_class(object) != 0 { object } else { Address::NULL }
}

/// X4's refresh of place `id`: true added, false no such place here (both counted) (mfresh_add).
pub fn add(id: u64) -> bool {
    if c_api::original_test() == 0 && (c_api::installed() == 0 || c_api::page_set() == 0) {
        return false;
    }
    let refreshed = guard::catch(Filter::Any, || {
        let object = resolve(id);
        if object.is_null() {
            return false;
        }
        let flags: u32 = c_api::MAP_FLAGS;
        c_api::map_refresh(object, c_api::KIND_VIEW, &flags, c_api::MAP_TRUNCATION, -1.0);
        true
    });
    let ok = refreshed.unwrap_or_else(|_| {
        STATE.faults.fetch_add(1, SeqCst);
        false
    });
    if ok {
        STATE.added.fetch_add(1, SeqCst);
    } else {
        STATE.missing.fetch_add(1, SeqCst);
    }
    ok
}
