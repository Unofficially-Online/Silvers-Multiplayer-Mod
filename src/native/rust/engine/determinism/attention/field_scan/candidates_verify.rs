//! One candidate X4 asked about: the loop's frame checked, X4's index, chain, verdict and position compared with
//! the gate's own run, and after a rejected one the scan and the hand-back that writes X4's loop frame so X4
//! resumes at the next candidate it must ask (C's fsc_same and fsc_candidate).
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(x <= y)` takes a NaN as the larger
#![allow(clippy::nonminimal_bool)] // the verdict's three cases as C writes them
use x4::Address;
use x4::data::field_generate_frame as frame;
use x4::float::to_u64_c;

use super::c_api::FIELD_REGION;
use super::candidates_find::{outside_find, scan_find};
use super::fault_latch::fault_latch;
use super::geometry_compute::geometry_compute;
use super::grid_compute::anchor_compute;
use super::shapes_read::{FLOAT_BYTES, float_read};
use super::state::STATE;
use super::types::{
    AUDIT, Context, DENSITY_MIN, DRAW_UNIT, EXTENT_KEY_BYTES, FRAME_KEY_BYTES, ORIGIN_KEY_BYTES,
};
use super::types::{chain_step, fault, mode};

/// What X4's density call passed for its candidate.
pub struct Candidate {
    /// The thread's context index.
    pub index: usize,
    /// The region.
    pub region: Address,
    /// The field.
    pub field: Address,
    /// X4's position for the candidate (three floats).
    pub point: Address,
    /// The loop's frame (the stub's rsp + 8).
    pub body: Address,
    /// X4's density for it.
    pub density: f32,
}

/// X4 rejects the candidate: |density| below 0.0001 or not a number (0xee9320: comiss, jb next).
pub fn density_rejects(density: f32) -> bool {
    !(density.abs() >= DENSITY_MIN)
}

/// The fill's key in the frame equals the context's (C's three fsc_same compares: rows, origin, first extent).
fn frame_same(c: &Context, body: Address) -> bool {
    body.offset(frame::proposed::ROWS).load_plain::<[u8; FRAME_KEY_BYTES]>() == c.frame.get()
        && body.offset(frame::proposed::ORIGIN).load_plain::<[u8; ORIGIN_KEY_BYTES]>() == c.origin.get()
        && body.offset(frame::proposed::EXTENT_Z).load_plain::<[u8; EXTENT_KEY_BYTES]>() == c.ext_z.get()
}

/// The candidate's index, count and chain words from X4's loop frame (C's five memcpy reads).
struct FrameWords {
    /// The candidate's index.
    k: u32,
    /// The number of candidates.
    count: u32,
    /// The chain state loaded for the candidate.
    s: u64,
    /// The chain state's copy.
    copy: u64,
    /// The candidate's own state.
    local: u64,
}

/// One candidate (C's fsc_candidate).
pub fn candidate_verify(call: &Candidate) {
    let c = &STATE.contexts[call.index];
    let body = call.body;
    let words = FrameWords {
        k: body.offset(frame::proposed::INDEX).load_plain::<u32>(),
        count: body.offset(frame::proposed::COUNT).load_plain::<u32>(),
        s: body.offset(frame::proposed::CHAIN_STATE).load_plain::<u64>(),
        copy: body.offset(frame::proposed::CHAIN_COPY).load_plain::<u64>(),
        local: body.offset(frame::proposed::CANDIDATE_STATE).load_plain::<u64>(),
    };
    let (k, count, s) = (words.k, words.count, words.s);
    // The candidate's own state is the chain state after its three draws, the copy is the chain state, the index
    // is below the count, the field is one of this region: anything else is not the loop this was written for.
    let l1 = chain_step(s);
    let l2 = chain_step(l1);
    let l3 = chain_step(l2);
    if k >= count
        || words.copy != s
        || words.local != l3
        || call.field.is_null()
        || call.field.offset(FIELD_REGION).load_plain::<Address>() != call.region
    {
        fault_latch(fault::FRAME, &STATE.bad_frame, k, count);
        return;
    }
    if !fill_follow(call, c, &words) {
        return;
    }
    c.counter.set(k);
    c.state.set(s);
    if c.usable.get() == 0 {
        return;
    }
    let rejected = density_rejects(call.density);
    let skipping = STATE.mode.get() == mode::SKIP && c.audited.get() >= AUDIT;
    if c.anchored.get() != 0 && !anchored_verify(call, c, &words, [l1, l2, l3], rejected, skipping) {
        return;
    }
    if !rejected {
        return; // X4 goes on with this candidate itself
    }
    c.rejected.set(c.rejected.get() + 1);
    if c.anchored.get() == 0 {
        anchor_compute(call.index, call.point, s);
        if c.usable.get() == 0 {
            return; // a capsule over the whole cell: X4 alone from here
        }
    }
    if c.predicted.get() == 0 {
        let (stop, state) = scan_find(c, call.index, k, count, s);
        c.stop.set(stop);
        c.stop_state.set(state);
        c.predicted.set(1);
        c.scans.set(c.scans.get() + 1);
    }
    if skipping && c.stop.get().wrapping_sub(1) > k {
        hand_back_apply(c, body, k);
    }
}

/// The same fill as before: X4's index and chain against the gate's run from the candidate last seen (false: a
/// fault); else a new fill: its key kept and its geometry built (C's `same` branch of fsc_candidate).
fn fill_follow(call: &Candidate, c: &Context, words: &FrameWords) -> bool {
    let (k, count, s, body) = (words.k, words.count, words.s, call.body);
    let same = c.have.get() != 0
        && c.body.get() == body
        && c.region.get() == call.region
        && c.field.get() == call.field
        && c.count.get() == count
        && frame_same(c, body);
    if same && k > c.counter.get() {
        // Without the arrival's exclusion every candidate comes here, so the index is the next one.
        if c.prefilter.get() == 0 && k != c.counter.get().wrapping_add(1) {
            fault_latch(fault::COUNTER, &STATE.bad_counter, k, count);
            return false;
        }
        let mut e = c.state.get();
        for _ in c.counter.get()..k {
            e = chain_step(e);
        }
        if e != s {
            fault_latch(fault::CHAIN, &STATE.bad_chain, k, count);
            return false;
        }
        return true;
    }
    c.body.set(body);
    c.region.set(call.region);
    c.field.set(call.field);
    c.count.set(count);
    c.frame.set(body.offset(frame::proposed::ROWS).load_plain::<[u8; FRAME_KEY_BYTES]>());
    c.origin.set(body.offset(frame::proposed::ORIGIN).load_plain::<[u8; ORIGIN_KEY_BYTES]>());
    c.ext_z.set(body.offset(frame::proposed::EXTENT_Z).load_plain::<[u8; EXTENT_KEY_BYTES]>());
    c.have.set(1);
    let _ = geometry_compute(call.index, body, call.region, call.field, call.point);
    true
}

/// A candidate after the anchor: the last scan's prediction, the position and the verdict against X4's (false:
/// a fault). C's `if (c->anchored)` block of fsc_candidate.
fn anchored_verify(
    call: &Candidate,
    c: &Context,
    words: &FrameWords,
    l: [u64; 3],
    rejected: bool,
    skipping: bool,
) -> bool {
    let (k, count, s) = (words.k, words.count, words.s);
    let predicted = c.predicted.get() != 0;
    let passed = predicted && k < c.stop.get();
    let at_stop = predicted && k == c.stop.get(); // the one the last scan stopped at
    if predicted && !passed {
        // What a hand-back at that scan's end leaves X4 with, against where X4 is.
        let mut e = c.stop_state.get();
        let mut i = c.stop.get().wrapping_sub(1);
        while i < k {
            e = chain_step(e);
            i += 1;
        }
        if e != s {
            fault_latch(fault::CHAIN, &STATE.bad_chain, k, count);
            return false;
        }
        if c.prefilter.get() == 0 && k != c.stop.get() {
            fault_latch(fault::COUNTER, &STATE.bad_counter, k, count);
            return false;
        }
        c.predicted.set(0);
    }
    if passed && !rejected {
        fault_latch(fault::VERDICT, &STATE.bad_verdict, k, count);
        return false;
    }
    if skipping {
        return true;
    }
    let u = [l[0] as u32, l[1] as u32, l[2] as u32];
    if !position_verify(call, c, k, count, &u) {
        return false;
    }
    let outside = outside_find(c, call.index, u[0], u[1], u[2]);
    if (outside && !rejected) || (passed && !outside) || (at_stop && outside) {
        fault_latch(fault::VERDICT, &STATE.bad_verdict, k, count);
        return false;
    }
    c.checked.set(c.checked.get() + 1);
    c.would_skip.set(c.would_skip.get() + u64::from(outside));
    if c.gridded.get() != 0 {
        c.grid_checked.set(c.grid_checked.get() + 1);
        c.grid_would_skip.set(c.grid_would_skip.get() + u64::from(outside));
    }
    if c.gridded.get() != 0 && c.fine.get() != 0 {
        c.fine_checked.set(c.fine_checked.get() + 1);
        c.fine_would_skip.set(c.fine_would_skip.get() + u64::from(outside));
    }
    c.audited.set(c.audited.get() + 1);
    true
}

/// The position the gate derives for this candidate against X4's; the largest difference in millionths of the
/// margin; false (a fault) past the margin (C's position block of fsc_candidate).
fn position_verify(call: &Candidate, c: &Context, k: u32, count: u32, u: &[u32; 3]) -> bool {
    let (f0, step, point0) = (c.f0.get(), c.step.get(), c.point0.get());
    let mut moved = [0.0f64; 3];
    let mut worst = 0.0f64;
    for (i, draw) in u.iter().enumerate() {
        let f = f64::from(*draw) * DRAW_UNIT - f0[i];
        for x in 0..3 {
            moved[x] += f * step[i][x];
        }
    }
    for x in 0..3 {
        let e = (point0[x] + moved[x] - f64::from(float_read(call.point.offset(x * FLOAT_BYTES)))).abs();
        if !(e <= worst) {
            worst = e;
        }
    }
    if !(worst <= c.worst.get()) {
        c.worst.set(worst);
        let eps = c.eps.get();
        let ppm = if !worst.is_nan() && worst < eps * 1000.0 {
            to_u64_c(worst / eps * 1_000_000.0)
        } else {
            1_000_000_000
        };
        if ppm > c.position_ppm.get() {
            c.position_ppm.set(ppm);
        }
        if !(worst <= c.eps.get()) {
            fault_latch(fault::POSITION, &STATE.bad_position, k, count);
            return false;
        }
    }
    true
}

/// The loop's index and chain state as X4 holds them at candidate stop - 1, written into its frame: its tail
/// goes on to candidate stop (C's hand-back; stores in C's order).
fn hand_back_apply(c: &Context, body: Address, k: u32) {
    let last = c.stop.get().wrapping_sub(1);
    let state = c.stop_state.get();
    let own = chain_step(chain_step(chain_step(state)));
    let n = u64::from(last.wrapping_sub(k));
    body.offset(frame::proposed::INDEX).store_plain::<u32>(last);
    body.offset(frame::proposed::CHAIN_STATE).store_plain::<u64>(state);
    body.offset(frame::proposed::CHAIN_COPY).store_plain::<u64>(state);
    body.offset(frame::proposed::CANDIDATE_STATE).store_plain::<u64>(own);
    c.counter.set(last);
    c.state.set(state);
    c.skipped.set(c.skipped.get() + n);
    c.handed.set(c.handed.get() + 1);
    if n > c.longest.get() {
        c.longest.set(n);
    }
}
