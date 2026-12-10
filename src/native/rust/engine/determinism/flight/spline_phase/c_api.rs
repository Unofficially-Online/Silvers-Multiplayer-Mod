//! What the C unit sees of the spline phase while C code still reads it (tools/dev/rust_shell.py): the state
//! core/gate.c, the passengers (diagnostics/watches/spline_calc_watch.h) and the tests read and write, the
//! functions they call, the two hooks X4's calculator thread enters through our stubs, and the C this module asks
//! for (spline.h's scw_phase_on, the passengers' rows and queue snapshots, the thread freezer, view_points'
//! compare-and-swap, world_created's portable keys).
use core::ffi::{c_char, c_int, c_long, c_uint, c_ulong, c_void};

use x4::c::{CRITICAL_SECTION, Volatile, flag, is, refer_slice, row, slice_mut};
use x4::data::spline_calculator::function::RUN;
use x4::data::spline_calculator::proposed::site::{
    RUN_ENTRY_SITE, RUN_RESUME_SITE, RUN_TRANSFORM_CALL_SITE, RUN_TRANSFORM_CALL_SITE_2,
};
use x4::data::spline_request::proposed::{INDEX, RUNTIME_ID};
use x4::data::steering_flight_control_model::proposed::site::{
    DOCK_PATH_JOB_ENTRY_SITE, DOCK_PATH_JOB_RESUME_SITE,
};
use x4::hook::Code;
use x4::patch::{CodePage, CodeWriter};
use x4::{Address, Cell, Ordering};

use super::copy_restore::{overlaps, restore_copy};
use super::entry_install::switch_xform;
use super::hook_install::install;
use super::hook_restore::restore;
use super::job_count::count_job;
use super::job_filter::{hold_job, run_route, run_steer, wait_delay};
use super::key_compute::{fnv, route_key, steer_key, steer_shape};
use super::phase_arm::arm_phase;
use super::queue_apply::apply_drain;
use super::site_verify::{check, entries_state, entry_state, owned, pins_ok, route_loop_ok, steer_loop_ok};
use super::site_verify::{xform_pins_ok, xform_rel, xform_state};
use super::state::STATE;
use super::status_write::write_status;
use super::types::{CODE, DRAIN_MS, ENTRIES, FNV_BASIS, LIST_BYTES, LIST_KEYS, PAGE, PHASE_WAIT_MS};
use super::types::{STEER_STUB, STEER_TRAMP, STOP_REASON, STUB, TRAMP, XFORM_SITES, XFORM_STUB};

/// X4's route request job (C's scw_fn): request and three words passed on.
pub type RouteFn = extern "C" fn(*mut c_void, *mut c_void, *mut c_void, *mut c_void) -> u64;
/// X4's steering path job (C's scw_steer_fn): the job.
pub type SteerFn = extern "C" fn(*mut c_void);

/// The two entries' 9.00 RVAs: the route request job's, the steering path job's (C's scw_entries).
pub const ENTRY_RVAS: [u32; ENTRIES] = [RUN_ENTRY_SITE.rva, DOCK_PATH_JOB_ENTRY_SITE.rva];
/// Where each trampoline resumes X4's job (entry + 7).
pub const RESUME_RVAS: [u32; ENTRIES] = [RUN_RESUME_SITE.rva, DOCK_PATH_JOB_RESUME_SITE.rva];
/// Each entry's stub on our page (C's scw_stubs).
pub const STUBS: [u32; ENTRIES] = [STUB, STEER_STUB];
/// The route job's two calls of the transform getter (C's scw_xform_sites).
pub const XFORM_SITE_RVAS: [u32; XFORM_SITES] = [RUN_TRANSFORM_CALL_SITE.rva, RUN_TRANSFORM_CALL_SITE_2.rva];

/// Where the calculator queues are: each lock, count and deque (X4's at the install; a test's own).
#[derive(Clone, Copy)]
pub struct QueuePlaces {
    /// The route queue's CRITICAL_SECTION.
    pub route_lock: Address,
    /// The route queue's count (u64).
    pub route_count: Address,
    /// The steering queue's CRITICAL_SECTION.
    pub steer_lock: Address,
    /// The steering queue's count (u64).
    pub steer_count: Address,
    /// The route queue's deque (four words).
    pub route_deque: Address,
    /// The steering queue's deque.
    pub steer_deque: Address,
}

/// The queues' places as C declares them (typed pointers the tests and the passengers assign).
#[repr(C)]
pub struct Queues {
    /// scw_queue_lock.
    pub route_lock: Cell<*mut CRITICAL_SECTION>,
    /// scw_queue_at.
    pub route_count: Cell<*const u64>,
    /// scw_steer_lock.
    pub steer_lock: Cell<*mut CRITICAL_SECTION>,
    /// scw_steer_at.
    pub steer_count: Cell<*const u64>,
    /// scw_route_deque.
    pub route_deque: Cell<*const u64>,
    /// scw_steer_deque.
    pub steer_deque: Cell<*const u64>,
}

impl Queues {
    /// All NULL (before the install).
    pub const fn new() -> Self {
        Self {
            route_lock: Cell::new(core::ptr::null_mut()),
            route_count: Cell::new(core::ptr::null()),
            steer_lock: Cell::new(core::ptr::null_mut()),
            steer_count: Cell::new(core::ptr::null()),
            route_deque: Cell::new(core::ptr::null()),
            steer_deque: Cell::new(core::ptr::null()),
        }
    }

    /// The places now.
    pub fn get(&self) -> QueuePlaces {
        QueuePlaces {
            route_lock: Address::new(self.route_lock.get() as usize),
            route_count: Address::new(self.route_count.get() as usize),
            steer_lock: Address::new(self.steer_lock.get() as usize),
            steer_count: Address::new(self.steer_count.get() as usize),
            route_deque: Address::new(self.route_deque.get() as usize),
            steer_deque: Address::new(self.steer_deque.get() as usize),
        }
    }

    /// The places set, in C's order (locks and counts, then the deques).
    pub fn set(&self, places: QueuePlaces) {
        self.route_lock.set(places.route_lock.as_c().cast());
        self.route_count.set(places.route_count.as_c().cast_const().cast());
        self.steer_lock.set(places.steer_lock.as_c().cast());
        self.steer_count.set(places.steer_count.as_c().cast_const().cast());
        self.route_deque.set(places.route_deque.as_c().cast_const().cast());
        self.steer_deque.set(places.steer_deque.as_c().cast_const().cast());
    }
}

impl Default for Queues {
    fn default() -> Self {
        Self::new()
    }
}

/// One queue's snapshot before a drain: its count, its hash and its listed keys (C's text).
#[derive(Clone, Copy)]
pub struct Snapshot {
    /// The jobs in the deque.
    pub count: u64,
    /// The hash of their keys.
    pub hash: u64,
    /// The first keys as text, NUL-terminated (empty when not taken).
    pub list: [u8; LIST_BYTES],
}

impl Default for Snapshot {
    fn default() -> Self {
        Self { count: 0, hash: 0, list: [0; LIST_BYTES] }
    }
}

/// Both queues' snapshots before a drain.
#[derive(Clone, Copy, Default)]
pub struct QueueSnapshot {
    /// The route queue.
    pub routes: Snapshot,
    /// The steering queue.
    pub steer: Snapshot,
}

/// A queue's lock and deque: the steering queue's when `steer`.
fn queue_of(steer: bool) -> (Address, Address) {
    let places = STATE.queues.get();
    if steer { (places.steer_lock, places.steer_deque) } else { (places.route_lock, places.route_deque) }
}

/// A queue's count, hash and listed keys through the passengers' snapshot; whether it was read.
pub fn snap_listed(steer: bool, out: &mut Snapshot) -> bool {
    let (lock, deque) = queue_of(steer);
    let list = out.list.as_mut_ptr().cast::<c_char>();
    is(snap_list_c(
        lock.as_c().cast(),
        deque.as_c().cast_const().cast(),
        flag(steer),
        &mut out.count,
        &mut out.hash,
        list,
    ))
}

/// A queue's count after a drain (its hash not kept; 0 when unreadable, as C's ignored answer leaves it).
pub fn snap(steer: bool) -> u64 {
    let (lock, deque) = queue_of(steer);
    let (mut count, mut ignored) = (0u64, 0u64);
    snap_c(lock.as_c().cast(), deque.as_c().cast_const().cast(), flag(steer), &mut count, &mut ignored);
    count
}

/// The drain's row (the passengers' rqw_row) into `out`; its length, 0 when it did not fit.
pub fn drain_row(
    out: &mut [u8],
    tick: u64,
    point: u32,
    parked: i32,
    before: &QueueSnapshot,
    left: (u64, u64),
    us: i64,
) -> i32 {
    let d = &STATE.drain;
    let get = |count: &x4::AtomicI64| count.load(Ordering::SeqCst);
    rqw_row_c(
        out.as_mut_ptr().cast(),
        out.len(),
        tick,
        point,
        before.routes.count,
        before.steer.count,
        c_long::from(parked),
        before.routes.hash,
        before.steer.hash,
        get(&d.route_n),
        get(&d.steer_n),
        d.xh.get(),
        left.0,
        left.1,
        get(&d.route_us),
        get(&d.steer_us),
        get(&d.route_max),
        get(&d.steer_max),
        us,
        before.routes.list.as_ptr().cast(),
        before.steer.list.as_ptr().cast(),
    )
}

/// A job's row (the passengers' rqw_job_row) into `out`; its length, 0 when it did not fit.
#[allow(clippy::too_many_arguments)]
pub fn job_row(
    out: &mut [u8],
    tick: u64,
    point: i32,
    steer: bool,
    key: u64,
    us: i64,
    distance: f64,
    radius: f64,
) -> i32 {
    rqw_job_row_c(
        out.as_mut_ptr().cast(),
        out.len(),
        tick,
        c_long::from(point),
        flag(steer),
        key,
        us,
        distance,
        radius,
    )
}

/// A route job's SPLINE_CALC row (the passengers' scw_row): its entry and exit (tick, inside the frame, us).
pub fn calc_row(
    out: &mut [u8],
    ins: (u64, bool, i64),
    outs: (u64, bool, i64),
    thread: u32,
    index: u32,
    key: u64,
) -> i32 {
    scw_row_c(
        out.as_mut_ptr().cast(),
        out.len(),
        ins.0,
        flag(ins.1),
        ins.2,
        outs.0,
        flag(outs.1),
        outs.2,
        thread,
        index,
        key,
    )
}

/// A passenger's row appended to the buffer (`n` of its bytes).
pub fn append(row: &[u8], n: i32) {
    append_c(row.as_ptr().cast(), n);
}

/// The buffered rows to the sink.
pub fn flush() {
    flush_c();
}

/// Microseconds since the gated frame began; -1 before the first.
pub fn us_since_frame() -> i64 {
    us_since_frame_c()
}

/// A runtime ID as a portable key.
pub fn portable(runtime: u64) -> u64 {
    portable_c(runtime)
}

/// spline.h's scw_phase_on (the phase holds the calculator; no spline update waits).
pub fn phase_on() -> i32 {
    phase_on_c()
}

/// spline.h's scw_phase_on set.
pub fn set_phase_on(on: bool) {
    store_phase_on_c(flag(on));
}

/// The thread freezer: every other thread suspended (kept C, determinism/float/portable_math.h).
pub fn freeze() -> bool {
    is(freeze_c())
}

/// The frozen threads resumed.
pub fn thaw() {
    thaw_c();
}

/// No frozen thread stands inside an entry's seven bytes (the kept C part, c_kept.h).
pub fn window_clear() -> bool {
    is(window_clear_c())
}

/// `expected` at a 9.00 RVA swapped for `value` by view_points' compare-and-swap; whether it was there.
pub fn swap_bytes(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    is(cas_c(rva, expected.as_ptr(), value.as_ptr(), expected.len() as c_uint))
}

/// The processor yielded to another ready thread.
pub fn switch_to_thread() {
    switch_c();
}

/// The passengers' transform hook for site `i` (None when C answers NULL).
pub fn xform_hook_code(i: u32) -> Option<Code> {
    Code::from_c(xform_hook_c(i))
}

/// Our hook for the steering entry (`steer`) or the route entry, as C names it.
pub fn hook_code(steer: bool) -> Code {
    if steer {
        Code::of::<SteerFn>(c_functions::scw_steer_hook)
    } else {
        Code::of::<RouteFn>(c_functions::scw_hook)
    }
}

/// A fresh page of `size` bytes near the route entry that `accept` takes; NULL when none (C's scw_alloc_page).
pub fn alloc_page_near(size: usize, accept: fn(Address) -> bool) -> Address {
    let anchor = x4::image::p(RUN.rva);
    Address::new(x4::patch::alloc_near(anchor, size, |page| accept(Address::new(page as usize))) as usize)
}

/// One write session over our page (the core's: protect, write, protect back, flush).
pub fn write_page(page: Address, body: impl FnOnce(&mut CodeWriter<PAGE>) -> bool) -> bool {
    CodePage::<PAGE>::from_c(page.as_c()).is_some_and(|page| page.write(body))
}

/// An address C passed.
fn at(pointer: *const c_void) -> Address {
    Address::new(pointer as usize)
}

/// X4's route job through the route trampoline on our page.
fn route_trampoline(request: *mut c_void, a2: *mut c_void, a3: *mut c_void, a4: *mut c_void) -> u64 {
    let original = STATE.page.get().offset(TRAMP as usize).as_c_fn::<RouteFn>();
    original.expect("scw_page route trampoline")(request, a2, a3, a4)
}

/// X4's steering job through the steering trampoline on our page.
fn steer_trampoline(job: *mut c_void) {
    let original = STATE.page.get().offset(STEER_TRAMP as usize).as_c_fn::<SteerFn>();
    original.expect("scw_page steering trampoline")(job);
}

x4::c_api! {
    module "determinism/flight/spline_phase" prefix x4scw;
    state {
        scw_installed: c_int = STATE.installed;
        scw_restored: c_int = STATE.restored;
        scw_page: *mut u8 = STATE.page;
        scw_any: Volatile<c_long> = STATE.any;
        scw_frame_open: Volatile<c_long> = STATE.frame_open;
        scw_frame_qpc: Volatile<i64> = STATE.frame_qpc;
        scw_qpc_hz: i64 = STATE.qpc_hz;
        scw_phase_event: *mut c_void = STATE.phase.event;
        scw_drain_ms: c_ulong = STATE.phase.drain_ms;
        scw_hold_ms: c_ulong = STATE.phase.hold_ms;
        scw_phase_drains: Volatile<i64> = STATE.phase.drains;
        scw_phase_jobs: Volatile<i64> = STATE.phase.jobs;
        scw_phase_held: Volatile<i64> = STATE.phase.held;
        scw_phase_timeouts: Volatile<i64> = STATE.phase.timeouts;
        scw_phase_max_us: Volatile<i64> = STATE.phase.max_us;
        scw_steer_calls: Volatile<i64> = STATE.phase.steer_calls;
        scw_steer_held: Volatile<i64> = STATE.phase.steer_held;
        scw_queue_lock: *mut CRITICAL_SECTION = STATE.queues.route_lock;
        scw_queue_at: *const u64 = STATE.queues.route_count;
        scw_steer_lock: *mut CRITICAL_SECTION = STATE.queues.steer_lock;
        scw_steer_at: *const u64 = STATE.queues.steer_count;
        scw_from: u64 = STATE.watch.from;
        scw_to: u64 = STATE.watch.to;
        scw_calls: Volatile<i64> = STATE.watch.calls;
        scw_in_frame_calls: Volatile<i64> = STATE.watch.in_frame_calls;
        scw_rows: Volatile<i64> = STATE.watch.rows;
        scw_dropped: Volatile<i64> = STATE.watch.dropped;
        scw_failures: Volatile<i64> = STATE.watch.failures;
        scw_stage: *const c_char = STATE.watch.stage;
        scw_route_deque: *const u64 = STATE.queues.route_deque;
        scw_steer_deque: *const u64 = STATE.queues.steer_deque;
        rqw_from: u64 = STATE.watch.rqw_from;
        rqw_to: u64 = STATE.watch.rqw_to;
        rqw_rows: Volatile<i64> = STATE.watch.rqw_rows;
        scw_parked: Volatile<c_long> = STATE.watch.parked;
        scw_point: Volatile<c_long> = STATE.watch.point;
        scw_d_route_n: Volatile<i64> = STATE.drain.route_n;
        scw_d_steer_n: Volatile<i64> = STATE.drain.steer_n;
        scw_d_route_us: Volatile<i64> = STATE.drain.route_us;
        scw_d_steer_us: Volatile<i64> = STATE.drain.steer_us;
        scw_d_route_max: Volatile<i64> = STATE.drain.route_max;
        scw_d_steer_max: Volatile<i64> = STATE.drain.steer_max;
        scw_d_xh: u64 = STATE.drain.xh;
        scw_route_us_sum: Volatile<i64> = STATE.drain.route_us_sum;
        scw_steer_us_sum: Volatile<i64> = STATE.drain.steer_us_sum;
        scw_route_us_max: Volatile<i64> = STATE.drain.route_us_max;
        scw_steer_us_max: Volatile<i64> = STATE.drain.steer_us_max;
        scw_xform_on: c_int = STATE.watch.xform_on;
        scw_xform_rows: Volatile<i64> = STATE.watch.xform_rows;
        scw_cur_key: u64 = STATE.watch.cur_key;
        scw_cur_index: u32 = STATE.watch.cur_index;
        scw_delay_ms: Volatile<c_long> = STATE.delay_ms;
        scw_delayed: Volatile<i64> = STATE.delayed;
        scw_original: [u8; 7] = STATE.original;
        scw_entries: [c_uint; 2] = STATE.entries;
        scw_xform_sites: [c_uint; 2] = STATE.xform_sites;
    }
    functions {
        fn scw_fnv(hash: u64, data: *const c_void, size: usize) -> u64 = fnv(hash, refer_slice(data.cast::<u8>(), size));
        fn scw_route_key(request: *const c_void) -> u64 = route_key(at(request));
        fn scw_steer_key(job: *const c_void) -> u64 = steer_key(at(job));
        fn scw_steer_shape(job: *const c_void, distance: *mut f64, radius: *mut f64) -> c_int = {
            match steer_shape(at(job)) {
                Some((d, r)) => {
                    slice_mut(distance, 1)[0] = d;
                    slice_mut(radius, 1)[0] = r;
                    1
                }
                None => 0,
            }
        };
        fn scw_job_done(steer: c_int, key: u64, us: i64) = count_job(steer, key, us);
        fn scw_phase_drain(point: c_uint) -> c_int = flag(apply_drain(point));
        fn scw_phase_hold(kind: c_long) = hold_job(kind);
        fn scw_delay_wait() = wait_delay();
        #[hook] fn scw_hook(request: *mut c_void, a2: *mut c_void, a3: *mut c_void, a4: *mut c_void) -> u64 =
            run_route(at(request), || route_trampoline(request, a2, a3, a4));
        #[hook] fn scw_steer_hook(job: *mut c_void) = run_steer(at(job), || steer_trampoline(job));
        fn scw_entry_state(i: c_uint) -> c_int = entry_state(i as usize);
        fn scw_state() -> c_int = entries_state();
        fn scw_loop_pins() -> c_int = flag(route_loop_ok());
        fn scw_steer_loop_pins() -> c_int = flag(steer_loop_ok());
        fn scw_pins() -> c_int = flag(pins_ok());
        fn scw_xform_rel(i: c_uint, target: *const c_void) -> i32 = xform_rel(i as usize, at(target));
        fn scw_xform_state(i: c_uint) -> c_int = xform_state(i as usize);
        fn scw_xform_pins() -> c_int = flag(xform_pins_ok());
        fn scw_overlaps(source: *const c_void, bytes: usize) -> c_int = flag(overlaps(at(source), bytes));
        fn scw_unpatch_copy(source: *const c_void, copy: *mut c_void, bytes: usize) = {
            if overlaps(at(source), bytes) {
                restore_copy(at(source), slice_mut(copy.cast::<u8>(), bytes));
            }
        };
        fn scw_xform_switch(install: c_int) -> c_int = flag(switch_xform(is(install)));
        fn scw_install() -> c_int = flag(install());
        fn scw_phase_arm() -> c_int = flag(arm_phase());
        fn scw_owned() -> c_int = flag(owned());
        fn scw_check() -> c_int = flag(check());
        fn scw_restore() = restore();
        fn scw_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, write_status);
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn boot_phase() -> c_int = "boot_phase";
        fn boot_mode() -> c_int = "boot_mode";
        fn portable_c(runtime: u64) -> u64 = "world_identity_portable(runtime)";
        fn phase_on_c() -> c_int = "scw_phase_on";
        fn store_phase_on_c(on: c_int) -> c_int = "(scw_phase_on = on)";
        fn freeze_c() -> c_int = "pmath_freeze()";
        fn thaw_c() -> c_int = "(pmath_thaw(), 0)";
        fn window_clear_c() -> c_int = "scw_window_clear()";
        fn cas_c(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int = "view_cas_bytes(rva, expected, value, n)";
        fn switch_c() -> c_int = "SwitchToThread()";
        fn snap_list_c(lock: *mut c_void, deque: *const c_void, steer: c_int, count: *mut u64, hash: *mut u64, list: *mut c_char) -> c_int = "scw_deque_snap_list(lock, deque, steer, count, hash, list)";
        fn snap_c(lock: *mut c_void, deque: *const c_void, steer: c_int, count: *mut u64, hash: *mut u64) -> c_int = "scw_deque_snap(lock, deque, steer, count, hash)";
        fn rqw_row_c(out: *mut c_char, capacity: usize, tick: u64, point: c_uint, routes: u64, steer: u64, parked: c_long, rh: u64, sh: u64, ran_r: i64, ran_s: i64, xh: u64, left_r: u64, left_s: u64, us_r: i64, us_s: i64, max_r: i64, max_s: i64, drain_us: i64, rk: *const c_char, sk: *const c_char) -> c_int = "rqw_row(out, capacity, tick, point, routes, steer, parked, rh, sh, ran_r, ran_s, xh, left_r, left_s, us_r, us_s, max_r, max_s, drain_us, rk, sk)";
        fn rqw_job_row_c(out: *mut c_char, capacity: usize, tick: u64, point: c_long, steer: c_int, key: u64, us: i64, distance: f64, radius: f64) -> c_int = "rqw_job_row(out, capacity, tick, point, steer, key, us, distance, radius)";
        fn scw_row_c(out: *mut c_char, capacity: usize, tick_in: u64, open_in: c_int, us_in: i64, tick_out: u64, open_out: c_int, us_out: i64, thread: c_ulong, index: u32, key: u64) -> c_int = "scw_row(out, capacity, tick_in, open_in, us_in, tick_out, open_out, us_out, thread, index, key)";
        fn append_c(row: *const c_char, n: c_int) -> c_int = "(scw_append(row, n), 0)";
        fn flush_c() -> c_int = "(scw_flush(), 0)";
        fn us_since_frame_c() -> i64 = "scw_us_since_frame()";
        fn xform_hook_c(i: c_uint) -> *const c_void = "scw_xform_hook(i)";
    }
    constants {
        SCW_STOP_REASON = STOP_REASON;
        SCW_STUB = STUB;
        SCW_TRAMP = TRAMP;
        SCW_XFORM_STUB = XFORM_STUB;
        SCW_STEER_STUB = STEER_STUB;
        SCW_STEER_TRAMP = STEER_TRAMP;
        SCW_CODE = CODE;
        SCW_PHASE_WAIT_MS = PHASE_WAIT_MS;
        SCW_DRAIN_MS = DRAIN_MS;
        SCW_LIST_KEYS = LIST_KEYS;
        SCW_XFORM_SITES = XFORM_SITES;
        SCW_ENTRIES = ENTRIES;
        SCW_FNV_BASIS = FNV_BASIS;
        SCW_INDEX = INDEX;
        SCW_RUNTIME = RUNTIME_ID;
    }
    c_includes {
        "determinism/flight/spline_phase/c_kept.h";
    }
}
