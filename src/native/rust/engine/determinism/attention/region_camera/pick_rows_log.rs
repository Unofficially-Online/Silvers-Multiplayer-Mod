//! The policy rows (C's rc_pick_note_full and its three short forms): one diagnostic row per object the policy
//! decided on, while the rows' tick window is open (native_gate_viewpoint_pick_rows), into the ring C keeps
//! (rc_pick_ring, read by the status rows and the tests). Written on any thread that decides: the pass threads,
//! the MoveWorker, the frame thread; each row's place is taken by one interlocked increment, the row itself is
//! written without a lock (a reader may see a row being written, as in C).
use x4::Address;
use x4::data::{component, thread_state};
use x4::{gate, tls};

use super::c_api::{PickRow, pick_row_put, pick_rows_from, pick_rows_ticks, world_key};
use super::object_standin_resolve::walk_start;

/// Who wrote a row: the MoveWorker (its thread block says it has the view).
const MOVER_MOVE_WORKER: u8 = 1;
/// Who wrote a row: the frame thread.
const MOVER_FRAME_THREAD: u8 = 2;
/// Who wrote a row: any other thread.
const MOVER_OTHER: u8 = 3;

/// What a row carries beside the object: a position, or three counters.
pub enum Extra {
    /// Nothing more.
    None,
    /// A position (three floats).
    Position([f32; 3]),
    /// Two counters and a third (C's a, b, pend).
    Counters([u32; 3]),
    /// Both a position and the counters.
    Both([f32; 3], [u32; 3]),
}

/// The rows' tick window is open now (C's test at the head of rc_pick_note_full).
pub fn rows_open() -> bool {
    let ticks = pick_rows_ticks();
    let from = pick_rows_from();
    let tick = gate::tick();
    ticks != 0 && tick >= from && tick <= from.wrapping_add(u64::from(ticks))
}

/// One row for `object` (a mass traffic object through its zone) decided at `site` with stand-in `two`.
pub fn note(site: u32, object: Address, kind: u32, two: i32, extra: Extra) {
    if !rows_open() {
        return;
    }
    let mut row = PickRow { tick: gate::tick(), site, two: two as u8, ..PickRow::default() };
    let (pos, counters) = match extra {
        Extra::None => (None, None),
        Extra::Position(pos) => (Some(pos), None),
        Extra::Counters(counters) => (None, Some(counters)),
        Extra::Both(pos, counters) => (Some(pos), Some(counters)),
    };
    if let Some(pos) = pos {
        row.has_pos = 1;
        row.pos = pos;
    }
    if let Some([a, b, pend]) = counters {
        row.has_ab = 1;
        row.a = a;
        row.b = b;
        row.pend = pend;
    }
    let at = if object.is_null() { object } else { walk_start(object, kind) };
    if !at.is_null() {
        row.runtime = at.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
        let mut class = 0;
        row.key = if row.runtime != 0 { world_key(row.runtime, &mut class) } else { 0 };
    }
    row.mover = mover();
    pick_row_put(&row);
}

/// Who is writing: the MoveWorker, the frame thread or another thread (C's order of the tests).
fn mover() -> u8 {
    if tls::block_load::<u32>(thread_state::VIEW_SELECTOR).is_some_and(|view| view != 0) {
        MOVER_MOVE_WORKER
    } else if gate::on_frame_thread() {
        MOVER_FRAME_THREAD
    } else {
        MOVER_OTHER
    }
}
