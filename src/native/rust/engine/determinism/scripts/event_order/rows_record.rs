//! Census rows are optional and published one by one after the ordered batch is visible.
use x4::data::thread_state;
use x4::guard::{self, Filter};
use x4::{Address, gate, tls};

use super::runs_identify::rva;
use super::types::{ROW_TICKS_MAX, ROWS};
use super::{c_api as state, passes_sort};

/// The thread's block is resolved outside the guard. A fault reading time contributes zero.
fn now() -> u64 {
    let block = tls::x4_block();
    guard::catch(Filter::Any, || {
        if block.is_null() { 0 } else { block.offset(thread_state::GAME_TIME).load_plain() }
    })
    .unwrap_or(0)
}

/// Missing events have no vtable. Count only exceptions as faults.
fn event_type(event: usize) -> u32 {
    let vtable =
        guard::catch(Filter::Any, || if event == 0 { 0 } else { Address::new(event).load_plain::<u64>() })
            .unwrap_or_else(|_| {
                state::add(&state::row_faults, 1);
                0
            });
    rva(vtable)
}

/// Publish rows in delivery order with a single time sample for the entire pass.
pub fn record(begin: u64, n: usize) {
    let time = now();
    let mut cursor = state::cursor() as u64;
    passes_sort::ordered(n, |at, run, entry| {
        let kind = event_type(entry.event);
        state::ring().with_mut(|ring| {
            let row = &mut ring[cursor as usize % ROWS];
            row.id = run.id;
            row.klass = run.klass as u8;
            row.source_type = run.kind;
            row.event_type = kind;
            row.due = entry.time;
            row.now = time;
            row.pass = state::passes.get() as u32;
            row.slot = (begin + u64::from(at)) as u32;
            row.tick = gate::tick() as u32;
            row.phase = gate::boot_phase() as u8;
        });
        cursor = cursor.wrapping_add(1);
        state::publish_cursor(cursor as i64);
    });
}

/// Arm once before the first tick. A repeated request must match the existing window.
pub fn arm(ticks: u32, from: u64) -> bool {
    window(ticks, from, false)
}

/// Keep every gated tick in the existing ring, with no per-step writes to the log.
pub fn arm_ring() -> bool {
    window(u32::MAX, 0, true)
}

/// Only the desync ring may bypass the diagnostic log's tick limit.
fn allowed(ticks: u32, ring: bool) -> bool {
    ring || ticks <= ROW_TICKS_MAX
}

/// Only the ring can keep recording after the maximum explicit window.
#[test]
fn the_unbounded_window_is_reserved_for_ring_mode() {
    assert!(allowed(u32::MAX, true));
    assert!(!allowed(u32::MAX, false));
    assert!(allowed(ROW_TICKS_MAX, false));
}

/// Publish one window before the load. Rearming must agree with the active window.
fn window(ticks: u32, from: u64, ring: bool) -> bool {
    if state::rows_armed() != 0 {
        return gate::active() && state::rows_ticks.get() == ticks && state::rows_from.get() == from;
    }
    if state::armed() == 0
        || state::installed.get() == 0
        || !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !allowed(ticks, ring)
    {
        return false;
    }
    state::rows_ticks.set(ticks);
    state::rows_from.set(from);
    state::publish_rows();
    true
}
