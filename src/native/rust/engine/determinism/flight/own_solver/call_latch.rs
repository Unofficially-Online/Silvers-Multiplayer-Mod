//! The wrapped solver call (MoveWorker, step slot 3): for this client's own ship, the words X4 put in since its
//! last call and the block after the call are latched, and a one-step replay is checked against X4's
//! (C: osolv_controller, osolv_post, osolv_between, osolv_before, osolv_after, osolv_hook).
use x4::data::{motion_solver, player_controller};
use x4::{Address, OwnTable};

use super::block_read::{CallArgs, take_call};
use super::c_api;
use super::clock_compute::now_us;
use super::deltas_compute::{bits, diff, put_words};
use super::state::STATE;
use super::step_compute::{bits_equal, step};
use super::types::{CLASS_ALL, Delta, RING, SolverState, WORDS};

/// The ring place of a tick.
pub fn ring_of(tick: u64) -> usize {
    (tick % RING as u64) as usize
}

/// The states after X4's call (C dereferences osolv_posts).
pub fn posts() -> OwnTable<SolverState, RING> {
    STATE.records.posts.get().expect("osolv_posts")
}

/// The records of what X4 put in (C dereferences osolv_deltas).
pub fn deltas() -> OwnTable<Delta, RING> {
    STATE.records.deltas.get().expect("osolv_deltas")
}

/// The work state (C dereferences osolv_work).
pub fn work() -> OwnTable<SolverState, 1> {
    STATE.records.work.get().expect("osolv_work")
}

/// The controller of the ship this client flies: player 1's, or the seated slot's (C's osolv_controller).
pub fn controller() -> Address {
    let k = c_api::stats_slot();
    if k == 1 {
        c_api::pnat_controller()
    } else if k >= 2 && k <= c_api::pilot_slots() && c_api::pslot_seated(k) != 0 {
        c_api::pslot_controller(k)
    } else {
        Address::new(0)
    }
}

/// The ring place of the state after X4's call of step `tick`, when kept (C's osolv_post).
pub fn post(tick: u64) -> Option<usize> {
    let n = STATE.records.notes.at(ring_of(tick));
    (tick != 0 && n.tick == tick && n.valid != 0).then_some(ring_of(tick))
}

/// The ring place of what X4 put in before its call of step `tick`, when whole (C's osolv_between).
pub fn between(tick: u64) -> Option<usize> {
    let i = ring_of(tick);
    let whole =
        deltas().with_mut(|d| tick != 0 && d[i].tick == tick && d[i].valid != 0 && d[i].overflow == 0);
    whole.then_some(i)
}

/// Before X4's call of step `tick`: what X4 put in since the state after its call of step tick-1 (C's
/// osolv_before).
fn latch_before(tick: u64, block: Address, args: &CallArgs) {
    let i = ring_of(tick);
    deltas().with_mut(|d| {
        d[i].tick = tick;
        d[i].valid = 0;
        d[i].count = 0;
    });
    let last = STATE.records.notes.at(ring_of(tick.wrapping_sub(1)));
    let Some(before) = post(tick.wrapping_sub(1)) else {
        return;
    };
    if last.block != block.value() {
        return;
    }
    let pre = STATE.records.pre.get().expect("osolv_pre");
    pre.with_mut(|p| take_call(&mut p[0], block, args));
    let (overflow, foreign) = deltas().with_mut(|d| {
        posts().with_mut(|posts| pre.with_mut(|p| diff(&mut d[i], &posts[before], &p[0])));
        d[i].valid = 1;
        (d[i].overflow, d[i].foreign)
    });
    if overflow != 0 {
        STATE.counters.overflows.bump();
    }
    if foreign != 0 {
        STATE.counters.foreigns.bump();
    }
}

/// After X4's call of step `tick`: the state after it, and with 'observe' a one-step replay from the step
/// before with everything X4 put in, compared with X4's (C's osolv_after).
fn latch_after(tick: u64, block: Address, args: &CallArgs) {
    let i = ring_of(tick);
    let mut note = STATE.records.notes.at(i);
    note.tick = tick;
    note.valid = 0;
    note.block = block.value();
    STATE.records.notes.set_at(i, note);
    posts().with_mut(|p| take_call(&mut p[i], block, args));
    note.valid = 1;
    STATE.records.notes.set_at(i, note);
    if !STATE.switches.checks.is_set() {
        return;
    }
    let (Some(before), Some(d)) = (post(tick.wrapping_sub(1)), between(tick)) else {
        STATE.counters.one_skipped.bump();
        return;
    };
    // one: from the step before with all X4 put in, its pose and velocity too
    work().with_mut(|w| {
        posts().with_mut(|p| w[0] = p[before]);
        deltas().with_mut(|dl| {
            put_words(&mut w[0], &dl[d], CLASS_ALL);
            w[0].pose = dl[d].pose;
            w[0].velocity = dl[d].velocity;
        });
    });
    if !step() {
        return;
    }
    let (words, exact) = work().with_mut(|w| {
        posts().with_mut(|p| {
            let (w, post) = (&w[0], &p[i]);
            let mut words = 0u32;
            if w.words != post.words {
                for k in 0..WORDS {
                    words += u32::from(w.words[k] != post.words[k]);
                }
            }
            (
                words,
                words == 0 && bits_equal(&w.pose, &post.pose) && bits(&w.velocity) == bits(&post.velocity),
            )
        })
    });
    STATE.counters.one.bump();
    STATE.counters.one_words.set(STATE.counters.one_words.get() + u64::from(words));
    if exact {
        STATE.counters.one_exact.bump();
    }
}

/// X4's solver call through the stub: X4's call once with its own arguments, latched around it for this
/// client's own ship in an admitted step on the MoveWorker (C's osolv_hook).
pub fn hook(block: Address, args: CallArgs, original: impl FnOnce() -> u64) -> u64 {
    let tick = c_api::stats_issued();
    let mut own = false;
    STATE.counters.calls.bump();
    let switches = &STATE.switches;
    if switches.armed.is_set()
        && !switches.failed.is_set()
        && c_api::stats_active() != 0
        && tick != 0
        && x4::os::thread_id() == c_api::ui_thread()
        && c_api::join_catching_up() == 0
    {
        let c = controller();
        if !c.is_null() && block == c.offset(player_controller::MOTION_SOLVER) {
            let i = ring_of(tick);
            let mut note = STATE.records.notes.at(i);
            if note.tick == tick {
                // twice in a step: not a step
                STATE.counters.again.bump();
                note.valid = 0;
                STATE.records.notes.set_at(i, note);
            } else {
                own = true;
            }
        }
    }
    let mut us = 0.0;
    if own {
        let t = now_us();
        latch_before(tick, block, &args);
        us = now_us() - t;
    }
    let result = original();
    if own {
        let t = now_us();
        latch_after(tick, block, &args);
        let mut times = STATE.timing.us.get();
        times[0] = us + now_us() - t;
        STATE.timing.us.set(times);
        STATE.counters.own.bump();
    }
    result
}

/// X4's solver, or the tests' stand-in (C: osolv_test_fn ? osolv_test_fn : X4P(OSOLV_TARGET)).
pub fn solver() -> c_api::SolveFn {
    STATE.test_solve.get().unwrap_or_else(|| motion_solver::function::SOLVE.as_c_fn())
}
