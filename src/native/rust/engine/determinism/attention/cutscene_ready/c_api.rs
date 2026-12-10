//! What the C unit sees of cutscene ready while C code still reads it (gate.c, the tests), the module's calls
//! into X4 through C's function table cr_fn (the tests fill fakes), and what it asks of its C neighbours.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::c::*;
use x4::data::{cutscene, cutscene_manager, cutscene_ready_event, event_source, memory, std_string};
use x4::{Address, CText};

use super::state::STATE;
use super::types::*;
use super::{
    cutscenes_apply, lua_export, module_arm, patch_restore, pins_verify, rows_log, site_read, status_write,
};

/// C's CR_TABLE by its C name (an array length).
const CR_TABLE: usize = TABLE;
/// A list node's cutscene (node[2] in C's cr_before_release; a fact owed in port_attention.facts).
pub const LIST_NODE_CUTSCENE: usize = 0x10;

/// C's cr_fns: X4's functions the module calls (filled at arming from the image; C tests fill fakes).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Functions {
    /// SMem::Allocate(size, -, -, -, alignment).
    pub alloc: Option<extern "C" fn(usize, usize, usize, usize, c_uint) -> *mut c_void>,
    /// std::string copy construct (destination, source).
    pub copy: Option<extern "C" fn(*mut c_void, *const c_void)>,
    /// EventSource::PostEventDeferred(source, event, time).
    pub post: Option<extern "C" fn(*mut c_void, *mut c_void, f64)>,
    /// The frame's game time into `*now`: 0 when there is none (pnat_time_tls).
    pub now: Option<extern "C" fn(*mut f64) -> c_int>,
}

impl Functions {
    /// No functions (before arming).
    pub const NONE: Self = Self { alloc: None, copy: None, post: None, now: None };

    /// The running image's functions (C's cr_use_image).
    pub fn from_image() -> Self {
        Self {
            alloc: Some(memory::function::ALLOCATE.as_c_fn()),
            copy: Some(std_string::proposed::function::COPY_CONSTRUCT.as_c_fn()),
            post: Some(event_source::function::POST_EVENT_DEFERRED.as_c_fn()),
            now: time_reader(),
        }
    }
}

x4::c_api! {
    module "determinism/attention/cutscene_ready" prefix x4cr;
    state {
        cr_fn: Functions = STATE.functions;
        cr_table: [Seen; CR_TABLE] = STATE.table;
        cr_armed: c_int = STATE.armed;
        cr_patched: c_int = STATE.patched;
        cr_restored: c_int = STATE.restored;
        cr_pins_checked: c_int = STATE.pins_checked;
        cr_posted: u64 = STATE.posted;
        cr_dropped: u64 = STATE.dropped;
        cr_seen: u64 = STATE.seen;
        cr_frames: u64 = STATE.frames;
        cr_last_id: u64 = STATE.last_id;
        cr_last_tick: u64 = STATE.last_tick;
        cr_failures: Volatile<i64> = STATE.failures;
        cr_stage: CText = STATE.stage;
        cr_base: Address = STATE.base;
        cr_row_head: c_uint = STATE.row_head;
        cr_row_tail: c_uint = STATE.row_tail;
    }
    functions {
        fn cr_pins() -> c_int = flag(pins_verify::pins_verify());
        fn cr_site() -> u16 = site_read::site_read();
        fn cr_owned() -> c_int = flag(site_read::site_owned());
        fn cr_take_row() -> *const c_char = row_pointer(rows_log::row_take());
        fn cr_before_release() -> c_int = flag(cutscenes_apply::cutscenes_apply());
        fn cr_arm() -> c_int = flag(module_arm::module_arm());
        fn cr_restore() = patch_restore::patch_restore();
        fn cr_status(out: *mut c_char, capacity: usize) -> c_int = {
            let mut row = x4::Row::begin_c(out, capacity);
            status_write::status_write(&mut row)
        };
    }
    lua {
        lua_cutscene_ready = lua_export::cutscene_ready;
        lua_cutscene_ready_status = lua_export::cutscene_ready_status;
        lua_cutscene_ready_row = lua_export::cutscene_ready_row;
    }
    imports {
        fn session_active() -> c_int = "stats.active != 0";
        fn issued_tick() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn path_installed() -> c_int = "path_installed";
        fn accept_ui() -> c_int = "accept_ui()";
        fn site_swap(expected: u16, value: u16) -> c_int = "cr_swap(expected, value)";
        fn time_reader() -> Option<extern "C" fn(*mut f64) -> c_int> = "pnat_time_tls";
        fn status_done_c(name: CText, out: *mut c_char, capacity: usize, answer: c_int) -> c_int =
            "srow_done(name, out, capacity, answer)";
    }
    constants {
        CR_TABLE = TABLE;
        CR_LIST_MAX = LIST_MAX;
        CR_ORIGINAL = ORIGINAL;
        CR_PATCHED = PATCHED;
        CR_DELAY = DELAY_SECONDS;
        CR_SITE = cutscene::proposed::site::POST_READY_SITE_10D7A82.rva;
        CR_MANAGER = cutscene_manager::global::INSTANCE.rva;
        CR_ACTIVE = cutscene_manager::CUTSCENES;
        CR_FLAG = cutscene::READY_POSTED;
        CR_KEY = cutscene::KEY;
        CR_ID = cutscene::ID;
        CR_EXTRA = cutscene::READY_EXTRA;
        CR_EVENT_VTABLE = cutscene_ready_event::global::VTABLE.rva;
        CR_ALLOCATE = memory::function::ALLOCATE.rva;
        CR_COPY = std_string::proposed::function::COPY_CONSTRUCT.rva;
        CR_POST = event_source::function::POST_EVENT_DEFERRED.rva;
    }
    layouts {
        type cr_fns = Functions { alloc: alloc, copy: copy, post: post, now: now };
        type cr_entry = Seen { cutscene: cutscene, id: id, first: first, seen: seen, posted: posted };
    }
    c_includes {
        // Kept C part: the site's 16-bit compare-and-swap (CORE-REQUESTS.md "cutscene_ready").
        "determinism/attention/cutscene_ready/c_kept.h";
    }
}

/// A ring row as C's `const char *`, NULL for none.
fn row_pointer(index: Option<usize>) -> *const c_char {
    match index {
        Some(index) => STATE.rows.as_ptr().cast::<[u8; ROW_BYTES]>().wrapping_add(index).cast::<c_char>(),
        None => core::ptr::null(),
    }
}

/// C's srow_done over a Rust buffer: the length to push, 0 for none.
pub fn status_done(name: CText, out: &mut [u8], answer: c_int) -> c_int {
    status_done_c(name, out.as_mut_ptr().cast::<c_char>(), out.len(), answer)
}

/// X4's allocation of `size` bytes at `alignment` (C's cr_fn.alloc(size, 0, 0, 0, alignment); unchecked in C).
pub fn allocate(size: usize, alignment: u32) -> Address {
    let alloc = STATE.functions.get().alloc.expect("cr_fn.alloc");
    Address::new(alloc(size, 0, 0, 0, alignment) as usize)
}

/// X4's std::string copy into `destination` from `source` (C's cr_fn.copy).
pub fn string_copy(destination: Address, source: Address) {
    let copy = STATE.functions.get().copy.expect("cr_fn.copy");
    copy(destination.as_c().cast::<c_void>(), source.as_c().cast_const().cast::<c_void>());
}

/// X4's deferred post of `event` by `source` at `time` (C's cr_fn.post).
pub fn post_deferred(source: Address, event: Address, time: f64) {
    let post = STATE.functions.get().post.expect("cr_fn.post");
    post(source.as_c().cast::<c_void>(), event.as_c().cast::<c_void>(), time);
}

/// The frame's game time into `now`; false when there is none (C's cr_fn.now(&now)).
pub fn time_now(now: &mut f64) -> bool {
    let read = STATE.functions.get().now.expect("cr_fn.now");
    read(core::ptr::from_mut(now)) != 0
}
