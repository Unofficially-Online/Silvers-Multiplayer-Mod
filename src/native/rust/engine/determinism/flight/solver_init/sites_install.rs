//! Install, check and restore: the sites' calls swapped to our page by view_points' compare-and-swap, the
//! page written and its unwind entry registered at arm; every tick the calls, the page and 16 windows
//! checked; X4's calls back at the stop (C: sinit_swap_at, sinit_restore, sinit_call_form, sinit_slot_fill,
//! sinit_arm, sinit_owned, sinit_check).
use x4::Ordering::SeqCst;
use x4::c::slice_mut;
use x4::data::memory::function::ALLOCATE;
use x4::float::{floor, to_i32_c, to_u32_c};
use x4::image::address;
use x4::patch::{PAGE_EXECUTE_READ, PAGE_READWRITE, flush_code, protect_code};
use x4::{CText, gate};

use super::c_api::{owned_due, site, swap_rel, unwind_register};
use super::call_check::{call_state, on, one_state, pin_ok, pins_ok, rel_at};
use super::measure_read::measure_tick;
use super::page_write::{alloc_near, alloc_stub_bytes, page_owned, thunk, write_page};
use super::state::STATE;
use super::types::{
    ALLOC_STUB, CHECK_PER_TICK, CROSS, MEASURE, MEASURE_FILL, OFF, PAGE_BYTES, SITES, SOLVERS_ONLY_SKIP,
    UNWIND, VERIFY, ZERO,
};

/// The call at `at` swapped from `from` to `to` (its rel32) by view_points' compare-and-swap (C's
/// sinit_swap_at).
fn swap_at(at: u32, from: usize, to: usize) -> bool {
    swap_rel(at + 1, rel_at(at, from).to_le_bytes(), rel_at(at, to).to_le_bytes())
}

/// The page's address (0: none).
fn page() -> usize {
    STATE.arming.page.get().value()
}

/// At the stop, and when arming fails half way: every call of ours back to X4's (C's sinit_restore).
pub fn restore() {
    let a = &STATE.arming;
    for i in 0..SITES {
        let s = site(i);
        let installed = a.installed.at(i);
        let ctor = address(s.ctor).value();
        if installed & 2 != 0 && one_state(s.call, ctor, page()) == 1 && swap_at(s.call, page(), ctor) {
            a.installed.set_at(i, a.installed.at(i) & !2);
        }
        let allocator = address(ALLOCATE.rva).value();
        let ours = thunk(i).value();
        let back = installed & 1 != 0 && one_state(s.alloc, allocator, ours) == 1;
        if back && swap_at(s.alloc, ours, allocator) {
            a.installed.set_at(i, a.installed.at(i) & !1);
        }
    }
    if a.armed.is_set() {
        a.armed.set(false);
        a.restored.set(true);
    }
}

/// gate.solver_init's call forms: the mode (1 zero, 2 measure, 3 cross, 4 verify) and the skip mask (None: C
/// leaves it); no arguments (mode 0): the release line's form, zeros at the motion solvers only.
pub fn call_form(m: f64, skip_in: f64) -> (i32, Option<u32>) {
    if m == 0.0 {
        return (ZERO, Some(SOLVERS_ONLY_SKIP));
    }
    let modes = [f64::from(ZERO), f64::from(MEASURE), f64::from(CROSS), f64::from(VERIFY)];
    if !m.is_finite() || !modes.contains(&m) {
        return (OFF, None);
    }
    let whole = skip_in.is_finite() && (0.0..=255.0).contains(&skip_in) && floor(skip_in) == skip_in;
    (to_i32_c(m), Some(if whole { to_u32_c(skip_in) } else { 0 }))
}

/// The byte slot `slot` fills with in `mode`: 'measure' the pattern; 'cross' the pattern on slots 2..N
/// (C's sinit_slot_fill).
pub fn slot_fill(mode: i32, slot: u32) -> u8 {
    let pattern = STATE.arming.pattern.get();
    if mode == MEASURE || (mode == CROSS && slot != 1) { pattern } else { 0 }
}

/// The page made, written (read-write, bytes, execute-read, flush) and its unwind entry registered; false
/// with the stage set when a step fails.
fn page_ready() -> bool {
    let a = &STATE.arming;
    if a.page.get().is_null() {
        a.page.set(alloc_near());
    }
    let page = a.page.get();
    if page.is_null() {
        a.stage.set(CText::of(c"memory"));
        return false;
    }
    if protect_code(page, PAGE_BYTES, PAGE_READWRITE).is_none() {
        a.stage.set(CText::of(c"page"));
        return false;
    }
    let n = write_page(slice_mut(page.as_c(), PAGE_BYTES), page.value());
    if protect_code(page, PAGE_BYTES, PAGE_EXECUTE_READ).is_none() {
        a.stage.set(CText::of(c"page"));
        return false;
    }
    flush_code(page, n);
    if !a.unwind_added.is_set() {
        let begin = ALLOC_STUB as u32;
        a.unwind_entry.set([begin, begin + alloc_stub_bytes() as u32, UNWIND as u32]);
        if !unwind_register(&a.unwind_entry, page) {
            a.stage.set(CText::of(c"unwind"));
            return false;
        }
        a.unwind_added.set(true);
    }
    true
}

/// The counters and 'measure''s queue and rows zeroed for a new arm.
fn counts_clear() {
    let c = &STATE.counts;
    let t = &STATE.tick;
    let m = &STATE.measure;
    for fills in &c.fills {
        fills.store(0, SeqCst);
    }
    c.bytes.store(0, SeqCst);
    c.count.store(0, SeqCst);
    for cell in [&t.last_count, &t.last_bytes, &t.peak_fills, &t.peak_bytes, &t.first_fills] {
        cell.set(0);
    }
    t.ticked.set(false);
    for counter in [&c.allocs, &c.other, &c.inplace] {
        counter.store(0, SeqCst);
    }
    for i in 0..SITES {
        c.site_allocs[i].store(0, SeqCst);
        c.site_other[i].store(0, SeqCst);
        c.site_first_other[i].store(0, SeqCst);
    }
    c.unknown.store(0, SeqCst);
    c.failures.store(0, SeqCst);
    m.pending_n.store(0, SeqCst);
    m.rows_n.set(0);
    m.measured.set(0);
    for seen in &m.site_seen {
        seen.store(0, SeqCst);
    }
}

/// Every site's call swapped to our page; on a refusal everything swapped so far goes back.
fn calls_swap() -> bool {
    let a = &STATE.arming;
    for i in 0..SITES {
        if !on(i) {
            continue;
        }
        let s = site(i);
        let (at, from, to, bit) = if s.alloc != 0 {
            (s.alloc, address(ALLOCATE.rva).value(), thunk(i).value(), 1)
        } else {
            (s.call, address(s.ctor).value(), page(), 2)
        };
        if !swap_at(at, from, to) {
            restore();
            a.stage.set(CText::of(c"cas"));
            return false;
        }
        a.installed.set_at(i, a.installed.at(i) | bit);
    }
    true
}

/// gate.solver_init's arming on the UI thread before the first frame; an identical rerun after a loading-UI
/// reload answers armed (C's sinit_arm).
pub fn arm(mode: i32, slot: u32, cats: u32, skip: u32, pattern: u32) -> bool {
    let a = &STATE.arming;
    if a.armed.is_set() {
        return gate::active() && mode == a.mode.get();
    }
    if !(ZERO..=VERIFY).contains(&mode) {
        a.stage.set(CText::of(c"mode"));
        return false;
    }
    let booting = gate::boot_mode() != 0 && gate::boot_phase() != 0;
    if !gate::active() || booting || gate::tick() != 0 || !gate::on_frame_thread() {
        return false;
    }
    if (0..SITES).any(|i| call_state(i) != 0) {
        a.stage.set(CText::of(c"site"));
        return false;
    }
    if !pins_ok() {
        a.stage.set(CText::of(c"pins"));
        return false;
    }
    if !page_ready() {
        return false;
    }
    a.pattern.set(if (1..=255).contains(&pattern) { pattern as u8 } else { MEASURE_FILL });
    a.mode.set(mode);
    a.fill_byte.set(slot_fill(mode, slot));
    a.cat_mask.set(cats & 0xff);
    a.skip_mask.set(skip & 0xff);
    counts_clear();
    if !calls_swap() {
        return false;
    }
    a.armed.set(true);
    a.restored.set(false);
    a.stage.set(CText::of(c"armed"));
    true
}

/// Every call is as arming left it (ours where the family is on, X4's elsewhere) and the page whole; true
/// when not armed (C's sinit_owned).
pub fn owned() -> bool {
    if !STATE.arming.armed.is_set() {
        return true;
    }
    (0..SITES).all(|i| call_state(i) == i32::from(on(i))) && page_owned()
}

/// The main thread's tick check: the calls and the page when due, then the next 16 windows; the fill counts
/// per tick; 'measure''s read-back. False (stop 254) on a change (C's sinit_check).
pub fn check() -> bool {
    let a = &STATE.arming;
    if owned_due() && !owned() {
        a.stage.set(CText::of(c"site_changed"));
        STATE.counts.failures.fetch_add(1, SeqCst);
        return false;
    }
    let t = &STATE.tick;
    for _ in 0..CHECK_PER_TICK {
        let i = t.check_at.get() as usize % SITES;
        t.check_at.set(t.check_at.get().wrapping_add(1));
        if !pin_ok(i) {
            a.stage.set(CText::of(c"block_changed"));
            STATE.counts.failures.fetch_add(1, SeqCst);
            return false;
        }
    }
    let c = STATE.counts.count.load(SeqCst);
    let b = STATE.counts.bytes.load(SeqCst);
    if !t.ticked.is_set() {
        t.ticked.set(true);
        t.first_fills.set(c);
    } else {
        if c - t.last_count.get() > t.peak_fills.get() {
            t.peak_fills.set(c - t.last_count.get());
        }
        if b - t.last_bytes.get() > t.peak_bytes.get() {
            t.peak_bytes.set(b - t.last_bytes.get());
        }
    }
    t.last_count.set(c);
    t.last_bytes.set(b);
    if a.mode.get() == MEASURE {
        measure_tick();
    }
    true
}
