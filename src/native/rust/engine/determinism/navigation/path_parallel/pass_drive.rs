//! The pass, on the pathing thread in RunPass's barrier wait, the manager's lock left (C: ppar_wait,
//! ppar_run_pass, ppar_pass): the walk, the helpers queued before the key stage so they share it, the keys,
//! the groups once built (largest first), the joins, the walk checked again, the splices, the deal file, the
//! cursors and the barrier; path_pass's own pass instead hands the write lock back and runs the tail stage.
//! Then the timings, the keyed turns' and the travel module's join timing.
use core::ffi::{c_ulong, c_void};
use core::mem::offset_of;
use core::sync::atomic::fence;

use x4::data::{job_thread_manager, pathing_batch, pathing_manager};
use x4::{Address, CText, Ordering, gate, image, os};

use super::c_api;
use super::deal_write::deal_write;
use super::groups_run::{read, spin, token_at, token_take, work};
use super::keyed_turns::alt_now;
use super::keys_stage::{keys_work, tail_work};
use super::lists_walk::walk_lists;
use super::state::STATE;
use super::tables_make::{fail_at, job, tables, us};
use super::types::{KEYED_MAX, PHASE_GROUPS, PHASE_KEYS, PHASE_TAIL, QueueFn, TOKENS, Token};
use super::update_replay::{barrier, readers_enter, readers_leave, run_inline, splice_all, walk_check};
use super::walk_finish::{make_schedule, walk_finish};

/// The manager's read/write lock RunPass holds (path_pass's PPASS_M_LOCK).
const MANAGER_LOCK: usize = 0x40;

/// A token's field set by C's InterlockedExchange.
fn set(t: Address, field: usize, value: i32) {
    c_api::exchange_long(t.offset(field), value);
}

/// Spun until the token's `field` reaches `count` (the other workers finish their pieces).
fn wait_for(t: Address, field: usize, count: i32) {
    let mut spins = 0u32;
    while read(t, field) < count {
        spin(&mut spins);
    }
}

/// The token's stage published after every write before it (C's MemoryBarrier, then the interlocked store).
fn publish(t: Address, phase: i32) {
    fence(Ordering::SeqCst);
    set(t, offset_of!(Token, phase), phase);
}

/// Up to `helpers` helper jobs queued on X4's JobThreadManager with token `t` (each holds a reference); the
/// jobs queued. A refused job ends the queueing (counted).
fn queue_helpers(t: Address, helpers: u32) -> u32 {
    let mut queued = 0;
    let payload = Address::new(STATE.payload.as_ptr() as usize);
    for _ in 0..helpers {
        STATE.payload.fill(0);
        payload.store_plain::<usize>(t.value());
        payload.offset(8).store_plain::<usize>(c_api::helper_entry().value());
        t.offset(offset_of!(Token, refs)).increment_i32();
        let manager = image::load_value::<usize>(&job_thread_manager::global::INSTANCE) as *mut c_void;
        let thunk = c_api::job_thunk().as_c().cast::<c_void>();
        let queue = STATE.tests.queue.get().or_else(|| c_api::queue_entry().as_c_fn::<QueueFn>());
        let r = queue.map_or(-1, |queue| queue(manager, thunk, payload.as_c().cast(), 1, 0));
        if r < 0 {
            t.offset(offset_of!(Token, refs)).decrement_i32();
            STATE.counters.queue_refused.fetch_add(1, Ordering::SeqCst);
            break;
        }
        queued += 1;
    }
    queued
}

/// path_stamp's event set when it is armed (the pass's batches are laid out).
fn lists_ready() {
    let event = c_api::lists_event();
    if !event.is_null() {
        c_api::event_set(event);
    }
}

/// The keyed turns' and the alternatives' timings of a pass that took `us`.
fn turn_timings(us: u64) {
    let t = &STATE.timings;
    let now = STATE.now.get();
    let a = alt_now() as usize;
    let turn = if now != 0 { (gate::tick() % u64::from(now)) as usize } else { KEYED_MAX };
    t.alt_passes.bump_at(a);
    t.alt_us.set_at(a, t.alt_us.at(a).wrapping_add(us));
    t.alt_full.set_at(a, t.alt_full.at(a).wrapping_add(u64::from(t.last_full.get())));
    if us > t.alt_max.at(a) {
        t.alt_max.set_at(a, us);
    }
    if turn < KEYED_MAX {
        t.turn_us.set_at(turn, t.turn_us.at(turn).wrapping_add(us));
        t.turn_full.set_at(turn, t.last_full.get());
    }
}

/// The pass's timings from its clock readings: the walk (`t0`..`t1`), the groups (`t1`..`t3`, the wait from
/// `t2`), the splice (`t3`..`t4`), the jobs' own time; the sums and the largest.
fn pass_timings(t0: i64, t1: i64, t2: i64, t3: i64, t4: i64) {
    let t = &STATE.timings;
    t.last_walk_us.set(us(t0, t1));
    t.last_pass_us.set(us(t1, t3));
    t.last_wait_us.set(us(t2, t3));
    t.last_splice_us.set(us(t3, t4));
    t.last_job_us.set(STATE.counters.job_us_acc.load(Ordering::SeqCst) as u64);
    t.sum_walk_us.set(t.sum_walk_us.get().wrapping_add(t.last_walk_us.get()));
    t.sum_pass_us.set(t.sum_pass_us.get().wrapping_add(t.last_pass_us.get()));
    t.sum_wait_us.set(t.sum_wait_us.get().wrapping_add(t.last_wait_us.get()));
    t.sum_splice_us.set(t.sum_splice_us.get().wrapping_add(t.last_splice_us.get()));
    t.sum_job_us.set(t.sum_job_us.get().wrapping_add(t.last_job_us.get()));
    if t.last_pass_us.get() > t.max_pass_us.get() {
        t.max_pass_us.set(t.last_pass_us.get());
    }
    if STATE.alts.get() != 0 || STATE.now.get() != 0 {
        turn_timings(us(t0, t4));
    }
}

/// path_pass's own pass after the splice: RunPass's write lock taken back for its last walk (left by
/// ppass_run), then the tail stage shared with the helpers; its time.
fn own_tail(t: Address, manager: Address, chunks: i32) {
    let u0 = os::performance_counter();
    c_api::pass_upgrade(manager.offset(MANAGER_LOCK));
    set(t, offset_of!(Token, tail_chunks), chunks);
    publish(t, PHASE_TAIL);
    tail_work(t);
    wait_for(t, offset_of!(Token, tail_done), chunks);
    let u1 = os::performance_counter();
    c_api::tail_timing(us(u0, u1));
}

/// The pass over the recorded batches. path_pass's own pass (its manager set): false when it did not run
/// (nothing updated, the write lock still held), else true with the write lock held again.
pub fn pass(manager: Address) -> bool {
    let n = STATE.pass_batches.get();
    let own_pass = !c_api::pass_manager().is_null();
    let t0 = os::performance_counter();
    STATE.dt.set(manager.offset(pathing_manager::PASS_DT).load_plain::<f32>());
    STATE.time.set(manager.offset(pathing_manager::PASS_TIME).load_plain::<f64>());
    if !tables() || !walk_lists() {
        if own_pass {
            return false;
        }
        run_inline(manager, n);
        return true;
    }
    // The helpers are queued before the key stage, so they share it; the groups follow once built.
    let t = token_take();
    for field in [
        offset_of!(Token, next),
        offset_of!(Token, done),
        offset_of!(Token, total),
        offset_of!(Token, key_next),
        offset_of!(Token, key_done),
        offset_of!(Token, key_fault),
        offset_of!(Token, tail_next),
        offset_of!(Token, tail_done),
        offset_of!(Token, tail_chunks),
    ] {
        set(t, field, 0);
    }
    set(t, offset_of!(Token, own), i32::from(own_pass));
    let ntasks = STATE.ntasks.get();
    let chunk = STATE.key_chunk.get();
    let chunks = (ntasks.wrapping_add(chunk).wrapping_sub(1) / chunk) as i32;
    set(t, offset_of!(Token, key_chunks), chunks);
    t.offset(offset_of!(Token, pass)).exchange_u64(STATE.timings.passes.get().wrapping_add(1));
    STATE.counters.job_us_acc.swap(0, Ordering::SeqCst);
    publish(t, PHASE_KEYS);
    let starts = STATE.counters.helper_starts.load(Ordering::SeqCst);
    let want = ntasks.saturating_sub(1);
    let helpers = if t.value() == token_at(TOKENS).value() { 0 } else { STATE.helpers.get().min(want) };
    let queued = queue_helpers(t, helpers);
    if !own_pass {
        lists_ready();
    }
    let k0 = os::performance_counter();
    keys_work(t);
    wait_for(t, offset_of!(Token, key_done), chunks);
    let k1 = os::performance_counter();
    let timings = &STATE.timings;
    timings.last_keys_us.set(us(k0, k1));
    timings.sum_keys_us.set(timings.sum_keys_us.get().wrapping_add(timings.last_keys_us.get()));
    let fault = read(t, offset_of!(Token, key_fault)) != 0;
    // the groups are always built: the last is never an own pass's
    if (own_pass && c_api::pass_keyed(i32::from(fault)) == 0) || fault || !walk_finish() {
        // The helpers released with nothing to do, then the pass as the inline mode runs it.
        if fault {
            STATE.stage.set(CText::of(c"keys_fault"));
        }
        publish(t, if own_pass { PHASE_TAIL } else { PHASE_GROUPS });
        t.offset(offset_of!(Token, refs)).decrement_i32();
        timings.last_helpers.set(queued);
        if own_pass {
            return false;
        }
        run_inline(manager, n);
        return true;
    }
    if own_pass {
        lists_ready(); // no agent moves to another batch any more
    }
    make_schedule(STATE.order.get());
    let t1 = os::performance_counter();
    readers_enter();
    let ngroups = STATE.ngroups.get();
    set(t, offset_of!(Token, total), ngroups as i32);
    publish(t, PHASE_GROUPS);
    c_api::dock_thread(1);
    let own = work(t);
    c_api::dock_thread(0);
    STATE.counters.own_groups.fetch_add(i64::from(own), Ordering::SeqCst);
    let t2 = os::performance_counter();
    wait_for(t, offset_of!(Token, done), ngroups as i32);
    let t3 = os::performance_counter();
    timings.last_joined.set(STATE.counters.helper_starts.load(Ordering::SeqCst).wrapping_sub(starts) as u64);
    readers_leave();
    c_api::dock_after(STATE.ntasks.get());
    if !walk_check() {
        fail_at(c"batch_changed");
    }
    splice_all();
    deal_write();
    for b in 0..n as usize {
        let j = job(b);
        if j.cursor_after != 0 {
            Address::new(j.batch).offset(pathing_batch::RESUME_NODE).store_plain::<usize>(j.cursor_after);
        }
    }
    if own_pass {
        own_tail(t, manager, chunks);
    } else {
        barrier(manager, n);
    }
    t.offset(offset_of!(Token, refs)).decrement_i32();
    let t4 = os::performance_counter();
    timings.last_helpers.set(queued);
    pass_timings(t0, t1, t2, t3, t4);
    timings.passes.bump();
    timings.batches.set(timings.batches.get().wrapping_add(u64::from(n)));
    timings.last_tick.set(gate::tick());
    if STATE.counters.failures.load(Ordering::SeqCst) == 0 {
        STATE.stage.set(CText::of(c"done"));
    }
    // The travel module's join timing (core/gate.c path_release): dispatch, the tasks' span, job time.
    c_api::travel_timing(t1 as u64, t4 as u64, timings.last_job_us.get());
    true
}

/// The recorded pass, on the pathing thread in RunPass's barrier wait (nothing when no batch was recorded).
fn run_pass() {
    let n = STATE.count.get();
    STATE.pass_open.set(false);
    STATE.count.set(0);
    STATE.pass_batches.set(n);
    if n == 0 {
        return;
    }
    pass(Address::new(image::load_value::<usize>(&pathing_manager::global::INSTANCE)));
}

/// RunPass's barrier wait (its call re-pointed here): the recorded pass first, then X4's wait.
pub fn wait(handle: *mut c_void, milliseconds: c_ulong) -> c_ulong {
    if STATE.pass_open.is_set() {
        run_pass();
    }
    c_api::wait_object(Address::new(handle as usize), milliseconds)
}
