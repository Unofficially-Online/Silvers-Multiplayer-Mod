//! What the C unit sees of cue naming (tools/dev/rust_shell.py): every function under its C name with the caller's
//! reader (md/cue_identity.h, md/script_rng, md/md_resume_rng, session/join, npc/npc_action, npc_pilot,
//! npc_provenance, players/missions and the tests call them by name), the refusal counter and text the status rows
//! and the tests read and reset by name. npc_action's cue-name cache (npc_names) is reached through imports.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Opaque, Volatile, cstr, flag, put, refer, row_length, slice, slice_mut};

use super::names_read::cue_name_with;
use super::paths_walk::{encode, fnv, path_with};
use super::refusals_write::{refused, text};
use super::state::STATE;
use super::strings_read::{cue_string, npc_string};
use super::types::{
    BAD_LEVEL, BAD_SCRIPT, BAD_SLOT, BAD_STRING, DEF, FNV_BASIS, LEVELS, NAME, NAME_LIMIT, NAME_MAX,
    NAMELESS_ROOT, OK, PARENT, Path, ReadFn, SCRIPT, SCRIPT_NAME, SLOT_MAX, SLOTS, TEXT, TOO_DEEP, TOO_LONG,
};

/// The caller's reader by its C pointer (C calls through it: NULL would fault).
fn reader(read: Option<ReadFn>) -> ReadFn {
    read.expect("cue_name reader")
}

/// The cue definition cache entry `slot` holds (0: free) (npc_action's npc_names[slot].definition).
pub fn name_definition(slot: usize) -> usize {
    name_definition_c(slot as c_uint)
}

/// The path cache entry `slot` holds, without its NUL (npc_action's npc_names[slot].cue).
pub fn name_cue<'a>(slot: usize) -> &'a [u8] {
    cstr(name_cue_c(slot as c_uint)).unwrap_or_default()
}

/// Fill cache entry `slot` with `definition` and the NUL-terminated `cue` (C's two stores and strcpy).
pub fn name_store(slot: usize, definition: usize, cue: &[u8]) {
    name_store_c(slot as c_uint, definition, cue.as_ptr().cast::<c_char>());
}

/// C's cue_path_with: `text` NULL for the key alone.
fn path_c(
    read: Option<ReadFn>,
    vtable: usize,
    s: usize,
    text: *mut c_char,
    capacity: usize,
    p: *mut Path,
) -> c_int {
    let mut path = Path::default();
    let named = if text.is_null() {
        path_with(reader(read), vtable, s, None, &mut path)
    } else {
        path_with(reader(read), vtable, s, Some(slice_mut(text.cast::<u8>(), capacity)), &mut path)
    };
    put(p, path);
    flag(named)
}

/// C's cue_path_text: the refusal of `p` as a status row, its length.
fn text_c(p: *const Path, out: *mut c_char, capacity: usize) -> c_int {
    let p = refer(p).copied().unwrap_or_default();
    row_length(out, capacity, |row| text(row, &p))
}

/// C's cue_path_refused.
fn refused_c(p: *const Path) {
    refused(&refer(p).copied().unwrap_or_default());
}

/// C's npc_cue_name_with: `out` is C's `char out[256]`.
fn npc_name_c(read: Option<ReadFn>, exec: Opaque, out: *mut c_char, npc_only: c_int) -> c_int {
    let out = slice_mut(out.cast::<u8>(), super::types::NPC_TEXT);
    cue_name_with(reader(read), exec.value(), out, npc_only != 0)
}

/// C's npc_string_with.
fn npc_string_c(read: Option<ReadFn>, address: usize, out: *mut c_char, capacity: usize) -> c_int {
    flag(npc_string(reader(read), address, slice_mut(out.cast::<u8>(), capacity)))
}

/// C's cue_string_with.
fn cue_string_c(read: Option<ReadFn>, at: usize, out: *mut c_char, capacity: usize, size: *mut u64) -> c_int {
    let mut held = 0u64;
    let n = cue_string(reader(read), at, slice_mut(out.cast::<u8>(), capacity), &mut held);
    put(size, held);
    n
}

/// C's cue_encode: the length, (size_t)-1 when `out` is too small.
fn encode_c(raw: *const c_char, n: usize, out: *mut c_char, capacity: usize) -> usize {
    encode(slice(raw.cast::<u8>(), n), slice_mut(out.cast::<u8>(), capacity)).unwrap_or(usize::MAX)
}

/// C's npc_encode: `raw` (a C string) encoded, 1 when it fits.
fn npc_encode_c(raw: *const c_char, out: *mut c_char, capacity: usize) -> c_int {
    flag(encode(cstr(raw).unwrap_or_default(), slice_mut(out.cast::<u8>(), capacity)).is_some())
}

x4::c_api! {
    module "determinism/scripts/md/cue_name" prefix x4cuen;
    state {
        cue_path_refusals: Volatile<i64> = STATE.refusals;
        cue_path_refusal: [c_char; 200] = STATE.refusal;
    }
    functions {
        fn cue_path_with(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>, vtable: usize,
            s: usize, text: *mut c_char, capacity: usize, p: *mut Path) -> c_int =
            path_c(read, vtable, s, text, capacity, p);
        fn cue_path_text(p: *const Path, out: *mut c_char, capacity: usize) -> c_int = text_c(p, out, capacity);
        fn cue_path_refused(p: *const Path) = refused_c(p);
        fn npc_cue_name_with(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>, exec: Opaque,
            out: *mut c_char, npc_only: c_int) -> c_int = npc_name_c(read, exec, out, npc_only);
        fn npc_string_with(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>, address: usize,
            out: *mut c_char, capacity: usize) -> c_int = npc_string_c(read, address, out, capacity);
        fn cue_string_with(read: Option<extern "C" fn(*const c_void, *mut c_void, usize) -> c_int>, at: usize,
            out: *mut c_char, capacity: usize, size: *mut u64) -> c_int = cue_string_c(read, at, out, capacity, size);
        fn cue_encode(raw: *const c_char, n: usize, out: *mut c_char, capacity: usize) -> usize =
            encode_c(raw, n, out, capacity);
        fn npc_encode(raw: *const c_char, out: *mut c_char, capacity: usize) -> c_int = npc_encode_c(raw, out, capacity);
        fn cue_fnv(h: u64, text: *const c_char, n: usize) -> u64 = fnv(h, slice(text.cast::<u8>(), n));
    }
    imports {
        fn name_definition_c(slot: c_uint) -> usize = "npc_names[slot].definition";
        fn name_cue_c(slot: c_uint) -> *const c_char = "npc_names[slot].cue";
        fn name_store_c(slot: c_uint, definition: usize, cue: *const c_char) =
            "(void)(npc_names[slot].definition = definition, strcpy(npc_names[slot].cue, cue))";
    }
    constants {
        CUE_PATH_NAME = NAME;
        CUE_PATH_SCRIPT = SCRIPT;
        CUE_PATH_PARENT = PARENT;
        CUE_PATH_DEF = DEF;
        CUE_PATH_SLOTS = SLOTS;
        CUE_PATH_SCRIPT_NAME = SCRIPT_NAME;
        CUE_PATH_NAME_MAX = NAME_MAX;
        CUE_PATH_LEVELS = LEVELS;
        CUE_PATH_SLOT_MAX = SLOT_MAX;
        CUE_PATH_TEXT = TEXT;
        CUE_PATH_VT = x4::data::cue::global::VTABLE.rva;
        CUE_FNV_BASIS = FNV_BASIS;
        NPC_NAME_LIMIT = NAME_LIMIT;
        CUE_PATH_OK = OK;
        CUE_PATH_BAD_SCRIPT = BAD_SCRIPT;
        CUE_PATH_BAD_LEVEL = BAD_LEVEL;
        CUE_PATH_TOO_DEEP = TOO_DEEP;
        CUE_PATH_BAD_STRING = BAD_STRING;
        CUE_PATH_NAMELESS_ROOT = NAMELESS_ROOT;
        CUE_PATH_BAD_SLOT = BAD_SLOT;
        CUE_PATH_TOO_LONG = TOO_LONG;
    }
    layouts {
        type cue_path = Path {
            key: key, length: length, check: check, depth: depth, cue: cue, script: script, at: at, parent: parent,
            vtable: vtable, def: def, own: own, size: size, slots: slots, why: why
        };
    }
}
