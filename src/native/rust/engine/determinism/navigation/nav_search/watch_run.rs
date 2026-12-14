//! The watch: one call of X4's search through our trampoline, timed and summed over its loop runs, and a
//! NAV_SEARCH row when the tick is in the watch's window. The thread's record of an enclosing run is kept and put
//! back (a search inside a search's caller).
use x4::c::Opaque;
use x4::{Address, Ordering, Row, gate, image, os};

use super::c_api;
use super::rows_write::{RowFields, append, row_write};
use super::search_count::close;
use super::state::STATE;
use super::types::{CALLER_RVA_END, ROW_BYTES, SearchFn};

/// X4's arguments of one search call (C's navs_hook parameters).
pub struct SearchCall {
    /// The search's first four arguments, as X4 passes them.
    pub a: Opaque,
    /// Second.
    pub b: Opaque,
    /// Third.
    pub c: Opaque,
    /// Fourth.
    pub d: Opaque,
    /// The agent's radius.
    pub radius: f32,
    /// Sixth.
    pub f: Opaque,
    /// Seventh.
    pub g: u8,
    /// The time limit in seconds.
    pub limit: f64,
}

/// The thread's letter for the row: 'f' the frame thread, 'm' main, 'o' other.
fn thread_letter() -> u8 {
    let id = os::thread_id();
    if id == gate::frame_thread() {
        b'f'
    } else if id == c_api::main_thread() {
        b'm'
    } else {
        b'o'
    }
}

/// The caller for the row: the 9.00 RVA of X4's return address, 0 without an image, at or below its base, or
/// past CALLER_RVA_END.
fn caller_rva(back: Address) -> u32 {
    let base = image::base() as usize;
    if base == 0 || back.value() <= base {
        return 0;
    }
    let rva = image::rva900_of(back);
    if rva < CALLER_RVA_END as usize { rva as u32 } else { 0 }
}

/// Run X4's search of `call` through the trampoline; `back` is X4's return address (the caller). The result as X4's.
pub fn watch_run(call: &SearchCall, back: Address) -> f32 {
    close();
    let saved = c_api::search.get();
    c_api::search.modify(|t| {
        t.total = 0;
        t.runs = 0;
        t.stop = 0;
        t.stop_steps = 0;
        t.open = 0;
    });
    let search = c_api::trampoline().as_c_fn::<SearchFn>().expect("nav search trampoline");
    let t0 = os::performance_counter();
    let result = search(call.a, call.b, call.c, call.d, call.radius, call.f, call.g, call.limit);
    let t1 = os::performance_counter();
    close();
    STATE.calls_seen.fetch_add(1, Ordering::SeqCst);
    let tick = gate::tick();
    let to = STATE.to.get();
    if to != 0 && tick >= STATE.from.get() && tick <= to {
        let thread = thread_letter();
        let caller = caller_rva(back);
        let hz = STATE.qpc_hz.get();
        let now = c_api::search.get();
        let fields = RowFields {
            tick,
            caller,
            thread,
            limit: call.limit,
            steps: now.total,
            runs: now.runs,
            stop: now.stop,
            stop_steps: now.stop_steps,
            result,
            us: if hz != 0 { t1.wrapping_sub(t0).wrapping_mul(1_000_000) / hz } else { -1 },
        };
        let mut out = [0u8; ROW_BYTES];
        let n = {
            let mut row = Row::begin(&mut out);
            row_write(&mut row, &fields);
            row.end()
        };
        if n != 0 {
            append(&out[..n as usize]);
        } else {
            STATE.dropped.fetch_add(1, Ordering::SeqCst);
        }
    }
    c_api::search.set(saved);
    c_api::search.modify(|t| t.open = 0);
    result
}
