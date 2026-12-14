//! Our thread: at the end of a step it flies each ship's copy on by X4's solver, the wanted velocities held, and
//! keeps the poses at the horizons (C: nsolv_fly, nsolv_look, nsolv_main).
use x4::guard::{Filter, catch};
use x4::math::isfinite;
use x4::thread::WAIT_FOREVER;
use x4::{Address, CText, Ordering::SeqCst};

use super::super::own_solver::{DONE_WORD, NO_POSE, Pose, STEP_WORD, TIME_WORD, clock, now_us};
use super::c_api;
use super::hook_copy::original;
use super::state::STATE;
use super::types::{AHEAD, HORIZONS, KINDS, RING};

/// A private solver call faulted: nothing more is flown.
fn fault() -> bool {
    STATE.failed.swap(1, SeqCst);
    STATE.stage.set(CText::of(c"fault"));
    false
}

/// The state at `from` flown AHEAD steps in the work state; `out` the poses at the horizons. False: a block X4
/// would not leave, a fault, or a pose that is none (C's nsolv_fly).
fn fly(from: Address, out: &mut [Pose; KINDS]) -> bool {
    let work = c_api::work_address();
    *c_api::state_at(work, 0) = *c_api::state_at(from, 0);
    let mut kind = 0;
    for k in 1..=AHEAD {
        {
            let w = c_api::state_at(work, 0);
            w.acceleration = [0; 4];
            w.local = w.velocity;
            if !clock(w) {
                return false;
            }
            let step = f64::from_bits(w.words[STEP_WORD]);
            let time = f64::from_bits(w.words[TIME_WORD]);
            let done = f64::from_bits(w.words[DONE_WORD]);
            if !(step > 1e-4 && isfinite(time) && isfinite(done)) || time - done > 2.0 {
                return false;
            }
        }
        let solve = original();
        if catch(Filter::Any, || c_api::solve_at(solve, work)).is_err() {
            return fault();
        }
        if k == HORIZONS[kind] {
            if !c_api::pose_from_bank(c_api::pose_address(work, 0), &mut out[kind]) {
                return false;
            }
            kind += 1;
        }
    }
    true
}

/// Fly every placed ship copied at `tick`; a copy X4 wrote over meanwhile is late (C's nsolv_look).
pub fn look(tick: u64) {
    let t = now_us();
    let half = (tick & 1) as usize;
    let at = (tick % RING as u64) as usize;
    for s in STATE.ships.iter().take(STATE.count.get() as usize) {
        if STATE.failed.load(SeqCst) != 0 {
            break;
        }
        let mut out = [NO_POSE; KINDS];
        if s.block.load(SeqCst) == 0 || s.tick[half].load(SeqCst) != tick as i64 {
            continue;
        }
        s.ahead[at].tick.swap(0, SeqCst);
        if !fly(c_api::state_address(s.states.get(), half), &mut out) {
            continue;
        }
        if s.tick[half].load(SeqCst) != tick as i64 {
            STATE.counters.late.fetch_add(1, SeqCst);
            continue;
        }
        s.ahead[at].pose.set(out);
        s.ahead[at].tick.swap(tick as i64, SeqCst);
        STATE.thread.flown.set(STATE.thread.flown.get() + 1);
    }
    let th = &STATE.thread;
    th.us.set(now_us() - t);
    th.us_sum.set(th.us_sum.get() + th.us.get());
    th.us_n.set(th.us_n.get() + 1);
    if th.us.get() > th.us_max.get() {
        th.us_max.set(th.us.get());
    }
}

/// Our thread: with the UI thread's floating-point control word, one look per set of the event until stopped
/// (C's nsolv_main).
pub extern "system" fn thread_main(_unused: Address) -> u32 {
    x4::float::set_mxcsr(STATE.thread.csr.get());
    loop {
        if let Some(event) = STATE.thread.event.get() {
            event.wait(WAIT_FOREVER);
        }
        if STATE.stop.load(SeqCst) != 0 {
            return 0;
        }
        if STATE.failed.load(SeqCst) == 0 {
            look(STATE.counters.tick.load(SeqCst) as u64);
        }
    }
}
