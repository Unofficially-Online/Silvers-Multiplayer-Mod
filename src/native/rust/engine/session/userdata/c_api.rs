//! What the C unit sees of the userdata view while C code still reads it (gate.c's tick and stop, the tests),
//! and what the module asks of C: accept_ui and the kept C part (session/userdata/c_kept.h: the shadow's C-heap
//! strings, X4's string record, the move of a document's keys, the export table entries, our page of jumps and
//! the arming that writes them).
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::c::*;
use x4::data::{game_client, lua as lua_facts, user_data};
use x4::{Address, CText};

use super::state::STATE;
use super::types::*;
use super::{documents_apply, documents_read, exports_filter, lua_export, pins_verify, state_encode};
use super::{status_write, view_restore};

/// X4's GetUserData / GetUserDataSigned export (C's udv_get_fn).
pub type GetFn = extern "C" fn(*const c_char) -> *const c_char;
/// X4's SetUserData export (C's udv_set_export_fn).
pub type SetExportFn = extern "C" fn(*const c_char, *const c_char);
/// X4's MD set (document, key, const std::string *value) -> bool (C's udv_doc_set_fn).
pub type DocSetFn = extern "C" fn(*mut c_void, *const c_char, *const c_void) -> c_char;
/// X4's MD remove (document, key) (C's udv_doc_remove_fn).
pub type DocRemoveFn = extern "C" fn(*mut c_void, *const c_char);

/// The first document's field as C names it (UDV_DOC_A).
const DOC_A: usize = game_client::USERDATA;
/// The second document's field as C names it (UDV_DOC_B).
const DOC_B: usize = game_client::USERDATA_SIGNED;
/// The profile pointer as C names it (UDV_PROFILE).
const PROFILE_RVA: u32 = game_client::global::INSTANCE.rva;
/// X4's lookup as C names it (UDV_LOOKUP).
const LOOKUP_RVA: u32 = user_data::proposed::function::USERDATA_LOOKUP.rva;
/// X4's MD set as C names it (UDV_SET).
const SET_RVA: u32 = user_data::proposed::function::USERDATA_SET.rva;
/// X4's MD remove as C names it (UDV_REMOVE).
const REMOVE_RVA: u32 = user_data::proposed::pin::USERDATA_REMOVE.rva;
/// The GetUserData export as C names it (UDV_EXPORT_GET).
const EXPORT_GET_RVA: u32 = lua_facts::proposed::function::GET_USER_DATA.rva;
/// The GetUserDataSigned export as C names it (UDV_EXPORT_GET_SIGNED).
const EXPORT_GET_SIGNED_RVA: u32 = lua_facts::proposed::function::GET_USER_DATA_SIGNED.rva;
/// The SetUserData export as C names it (UDV_EXPORT_SET).
const EXPORT_SET_RVA: u32 = lua_facts::proposed::function::SET_USER_DATA.rva;

x4::c_api! {
    module "session/userdata" prefix x4udv;
    state {
        udv_armed: c_int = STATE.armed;
        udv_installed: c_int = STATE.installed;
        udv_why: CText = STATE.why;
        udv_get_orig: Option<extern "C" fn(*const c_char) -> *const c_char> = STATE.calls.get;
        udv_get_signed_orig: Option<extern "C" fn(*const c_char) -> *const c_char> = STATE.calls.get_signed;
        udv_set_orig: Option<extern "C" fn(*const c_char, *const c_char)> = STATE.calls.set;
        udv_doc_set: Option<extern "C" fn(*mut c_void, *const c_char, *const c_void) -> c_char> = STATE.calls.doc_set;
        udv_doc_remove: Option<extern "C" fn(*mut c_void, *const c_char)> = STATE.calls.doc_remove;
        udv_moved: Volatile<i64> = STATE.counts.moved;
        udv_ui_writes: Volatile<i64> = STATE.counts.ui_writes;
        udv_ui_reads: Volatile<i64> = STATE.counts.ui_reads;
        udv_shadow_hits: Volatile<i64> = STATE.counts.shadow_hits;
        udv_sim_writes: Volatile<i64> = STATE.counts.sim_writes;
        udv_full: Volatile<i64> = STATE.counts.full;
        udv_restored_keys: Volatile<i64> = STATE.counts.restored_keys;
        udv_restore_removed: Volatile<i64> = STATE.counts.restore_removed;
        udv_saved_keys: Volatile<i64> = STATE.counts.saved_keys;
        udv_last_sim: [c_char; 64] = STATE.last_sim;
    }
    functions {
        fn udv_pins() -> c_int = flag(pins_verify::pins());
        fn udv_document(which: u32) -> *mut u8 = documents_read::document(which as usize).as_c();
        fn udv_children(doc: *mut u8, items: *mut *mut *mut u8) -> usize = {
            let (data, count) = documents_read::children(Address::new(doc as usize));
            put(items, data.as_c().cast::<*mut u8>());
            count
        };
        fn udv_child(child: *mut u8, name: *mut *const c_char, value: *mut c_char, cap: usize) -> c_int = {
            let read = documents_read::child(Address::new(child as usize), slice_mut(value.cast::<u8>(), cap));
            if let Some(text) = read.name {
                put(name, text.as_c().cast_const().cast::<c_char>());
            }
            flag(read.ok)
        };
        fn udv_state(out: *mut c_char, cap: usize) -> c_int = state_encode::state(slice_mut(out.cast::<u8>(), cap));
        fn udv_restore_state(text: *const c_char) -> c_int =
            cstr(text).map_or(0, |text| flag(documents_apply::restore_state(text)));
        fn udv_restore() = view_restore::restore();
        fn udv_status(out: *mut c_char, cap: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, cap);
            status_write::status(&mut row, cap)
        };
        #[hook] fn udv_get_user_data(name: *const c_char) -> *const c_char =
            exports_filter::get(CText::from_c(name)).as_ptr();
        #[hook] fn udv_get_user_data_signed(name: *const c_char) -> *const c_char =
            exports_filter::get_signed(CText::from_c(name)).as_ptr();
        #[hook] fn udv_set_user_data(name: *const c_char, value: *const c_char) =
            exports_filter::set(CText::from_c(name), CText::from_c(value));
    }
    lua {
        lua_userdata_view = lua_export::userdata_view;
        lua_userdata_status = lua_export::userdata_status;
        lua_userdata_state = lua_export::userdata_state;
        lua_userdata_restore = lua_export::userdata_restore;
    }
    imports {
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn arm_c() -> c_int = "udv_arm()";
        fn unpatch_c() = "udv_unpatch()";
        fn shadow_get_c(key: CText) -> CText = "udv_shadow_get(key)";
        fn shadow_put_c(key: CText, value: CText) -> c_int = "udv_shadow_put(key, value)";
        fn shadow_count_c() -> c_uint = "udv_count";
        fn string_c(record: *mut StringRecord, text: *const c_char) = "udv_string(record, text)";
    }
    constants {
        UDV_STOP_REASON = STOP_REASON;
        UDV_KEY = KEY_BYTES;
        UDV_VALUE = VALUE_BYTES;
        UDV_STATE_MAX = STATE_BYTES;
        UDV_EXPORTS = EXPORTS;
        UDV_DOC_A = DOC_A;
        UDV_DOC_B = DOC_B;
        UDV_PROFILE = PROFILE_RVA;
        UDV_LOOKUP = LOOKUP_RVA;
        UDV_SET = SET_RVA;
        UDV_REMOVE = REMOVE_RVA;
        UDV_EXPORT_GET = EXPORT_GET_RVA;
        UDV_EXPORT_GET_SIGNED = EXPORT_GET_SIGNED_RVA;
        UDV_EXPORT_SET = EXPORT_SET_RVA;
    }
    layouts {
        type udv_string_t = StringRecord { u: text, size: size, cap: cap };
    }
    c_includes {
        "session/userdata/c_kept.h";
    }
}

/// The UI thread asks (accept_ui: gate.start named it, the gate runs).
pub fn accept_ui() -> bool {
    is(accept_ui_c())
}

/// The kept C arming (udv_arm): true when armed.
pub fn arm() -> bool {
    is(arm_c())
}

/// The kept C unpatch: X4's export entries back where ours are (udv_unpatch).
pub fn unpatch() {
    unpatch_c()
}

/// The shadow's value of `key`, NULL when it has none (the kept C udv_shadow_get).
pub fn shadow_get(key: CText) -> CText {
    shadow_get_c(key)
}

/// `key` = `value` into the shadow (the kept C udv_shadow_put; refused silently as C ignores its answer).
pub fn shadow_put(key: CText, value: CText) {
    let _ = shadow_put_c(key, value);
}

/// Keys in the shadow (the kept C udv_count).
pub fn shadow_count() -> u32 {
    shadow_count_c()
}

/// X4's GetUserData (udv_get_orig; called unchecked in C).
pub fn original_get(name: CText) -> CText {
    let get = STATE.calls.get.get().expect("udv_get_orig");
    CText::from_c(get(name.as_ptr()))
}

/// X4's GetUserDataSigned (udv_get_signed_orig; called unchecked in C).
pub fn original_get_signed(name: CText) -> CText {
    let get = STATE.calls.get_signed.get().expect("udv_get_signed_orig");
    CText::from_c(get(name.as_ptr()))
}

/// X4's SetUserData (udv_set_orig; called unchecked in C).
pub fn original_set(name: CText, value: CText) {
    let set = STATE.calls.set.get().expect("udv_set_orig");
    set(name.as_ptr(), value.as_ptr())
}

/// X4's MD remove of the 0-ended `key` from `doc` (udv_doc_remove; called unchecked in C).
pub fn doc_remove(doc: Address, key: &[u8]) {
    let remove = STATE.calls.doc_remove.get().expect("udv_doc_remove");
    remove(doc.as_c().cast::<c_void>(), key.as_ptr().cast::<c_char>())
}

/// X4's MD set of the 0-ended `key` to the 0-ended `value` in `doc`, through X4's string record built by the
/// kept C udv_string: true when X4 took it (udv_doc_set; called unchecked in C).
pub fn doc_set(doc: Address, key: &[u8], value: &[u8]) -> bool {
    let mut record = StringRecord::default();
    string_c(&mut record, value.as_ptr().cast::<c_char>());
    let set = STATE.calls.doc_set.get().expect("udv_doc_set");
    set(
        doc.as_c().cast::<c_void>(),
        key.as_ptr().cast::<c_char>(),
        (&record as *const StringRecord).cast::<c_void>(),
    ) != 0
}
