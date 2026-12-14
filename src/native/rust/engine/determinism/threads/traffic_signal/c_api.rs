//! What the C unit sees of traffic signal while C code still reads it (tools/dev/rust_shell.py): the state the
//! tests read and set, the functions core/gate.c and the tests call, the Lua methods, the site table (C data the
//! tests read too) and the C this module asks for (gate.c's UI thread and pin report, the thread freezer).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{flag, row, slice_mut};
use x4::data::component::global::VIEW_CACHE_NO_READERS_EVENT;
use x4::data::component_view_cache::global::{LOCK, READERS};
use x4::patch::{CodePage, CodeWriter};
use x4::thread::Handle;
use x4::{Address, Cell};

use super::copy_restore::{overlaps, unpatch_copy};
use super::lua_export;
use super::signal_arm::arm;
use super::sites_restore::restore;
use super::sites_verify::{check, view_ok};
use super::state::STATE;
use super::status_write::write_status;
use super::types::{BEFORE, Data, PAGE, R14, R15, RAX, RSI, SITES, STRIDE, VIEW};

/// The view caches' reader count's RVA (TSIG_VIEW_COUNT).
const VIEW_COUNT_RVA: u32 = READERS.rva;
/// The view caches' CRITICAL_SECTION's RVA (TSIG_VIEW_SECTION).
const VIEW_SECTION_RVA: u32 = LOCK.rva;
/// The view caches' no-readers event's RVA (TSIG_VIEW_EVENT).
const VIEW_EVENT_RVA: u32 = VIEW_CACHE_NO_READERS_EVENT.rva;

/// The record behind the stubs as C declares it (`tsig_data *tsig_live`; the tests read its counts).
#[repr(C)]
pub struct Live {
    /// tsig_live.
    pub data: Cell<*mut Data>,
}

impl Live {
    /// NULL (before the first arm).
    pub const fn new() -> Self {
        Self { data: Cell::new(core::ptr::null_mut()) }
    }

    /// The record's address.
    pub fn get(&self) -> Address {
        Address::new(self.data.get() as usize)
    }

    /// The record at `at`.
    pub fn set(&self, at: Address) {
        self.data.set(at.as_c().cast());
    }
}

impl Default for Live {
    fn default() -> Self {
        Self::new()
    }
}

/// Site i's 9.00 RVA (the C table).
pub fn site_rva(i: usize) -> u32 {
    site_rva_c(i as c_uint)
}

/// Where site i's lock is (RSI, RAX, R14, R15 or VIEW).
pub fn site_lock(i: usize) -> u32 {
    site_lock_c(i as c_uint)
}

/// The bytes of site i's release in front of its call.
pub fn site_before(i: usize) -> usize {
    site_before_c(i as c_uint) as usize
}

/// Byte k of site i's release as the table holds it.
pub fn site_byte(i: usize, k: usize) -> u8 {
    site_byte_c(i as c_uint, k as c_uint)
}

/// The gate's UI thread.
pub fn ui_thread() -> u32 {
    ui_thread_c()
}

/// The gate accepts a Lua call on the UI thread now.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// The gate's report of the first pin that failed.
pub fn set_pin_failed_rva(rva: u32) {
    set_pin_failed_rva_c(rva);
}

/// The thread freezer (portable math's kept C): every other thread suspended and the page-protection lock held.
pub fn freeze() -> bool {
    freeze_c() != 0
}

/// The frozen threads resumed and the lock left.
pub fn thaw() {
    thaw_c();
}

/// The number of threads the freezer holds.
pub fn frozen_count() -> usize {
    frozen_count_c() as usize
}

/// Frozen thread `i`'s handle.
pub fn frozen_thread(i: usize) -> Option<Handle> {
    Handle::from_raw(frozen_thread_c(i as c_uint))
}

/// A fresh page pair (stubs, then the record) near `anchor` that `accept` takes; NULL when none (C's
/// tsig_alloc_page).
pub fn alloc_page_near(anchor: Address, accept: fn(usize) -> bool) -> Address {
    Address::new(x4::patch::alloc_near(anchor.as_c(), 2 * PAGE, |page| accept(page as usize)) as usize)
}

/// One write session over the stubs' page (the gate's code_protect read-write, `body`, read-execute, flush).
pub fn write_page(page: Address, body: impl FnOnce(&mut CodeWriter<PAGE>) -> bool) -> bool {
    CodePage::<PAGE>::from_c(page.as_c()).is_some_and(|page| page.write(body))
}

/// An address C passed.
fn at(pointer: *const c_void) -> usize {
    pointer as usize
}

x4::c_api! {
    module "determinism/threads/traffic_signal" prefix x4tsig;
    state {
        tsig_page: *mut u8 = STATE.page;
        tsig_live: *mut Data = STATE.live.data;
        tsig_installed: c_int = STATE.installed;
        tsig_restored: c_int = STATE.restored;
        tsig_intact: c_int = STATE.intact;
        tsig_busy: c_uint = STATE.busy;
        tsig_failures: u64 = STATE.failures;
        tsig_stage: *const c_char = STATE.stage;
        tsig_set_event_test: *mut c_void = STATE.set_event_test;
    }
    functions {
        fn tsig_overlaps(source: *const c_void, bytes: usize) -> c_int = flag(overlaps(at(source), bytes));
        fn tsig_unpatch_copy(source: *const c_void, copy: *mut c_void, bytes: usize) =
            unpatch_copy(at(source), bytes, || slice_mut(copy.cast::<u8>(), bytes));
        fn tsig_view_ok(site: *const u8, before: c_uint) -> c_int =
            flag(view_ok(Address::new(site as usize), before as usize));
        fn tsig_arm() -> c_int = flag(arm());
        fn tsig_check() = check();
        fn tsig_restore() = restore();
        fn tsig_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, write_status);
    }
    lua {
        lua_traffic_signal = lua_export::traffic_signal;
        lua_traffic_signal_status = lua_export::traffic_signal_status;
    }
    imports {
        fn site_rva_c(i: c_uint) -> c_uint = "tsig_sites[i].rva";
        fn site_lock_c(i: c_uint) -> c_uint = "tsig_sites[i].lock";
        fn site_before_c(i: c_uint) -> c_uint = "tsig_sites[i].before";
        fn site_byte_c(i: c_uint, k: c_uint) -> u8 = "tsig_sites[i].bytes[k]";
        fn ui_thread_c() -> u32 = "ui_thread";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn set_pin_failed_rva_c(rva: c_uint) = "(void)(pin_failed_rva = rva)";
        fn freeze_c() -> c_int = "pmath_freeze()";
        fn thaw_c() -> c_int = "(pmath_thaw(), 0)";
        fn frozen_count_c() -> c_uint = "pmath_frozen_count";
        fn frozen_thread_c(i: c_uint) -> *mut c_void = "pmath_frozen[i]";
    }
    constants {
        TSIG_RSI = RSI;
        TSIG_RAX = RAX;
        TSIG_R14 = R14;
        TSIG_R15 = R15;
        TSIG_VIEW = VIEW;
        TSIG_SITES = SITES;
        TSIG_PAGE = PAGE;
        TSIG_STRIDE = STRIDE;
        TSIG_BEFORE = BEFORE;
        TSIG_VIEW_COUNT = VIEW_COUNT_RVA;
        TSIG_VIEW_SECTION = VIEW_SECTION_RVA;
        TSIG_VIEW_EVENT = VIEW_EVENT_RVA;
    }
    layouts {
        type tsig_data = Data { slot: slot, set_event: set_event, spared: spared, signalled: signalled };
    }
}
