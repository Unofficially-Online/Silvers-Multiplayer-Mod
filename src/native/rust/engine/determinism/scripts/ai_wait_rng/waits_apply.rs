//! The keyed call: X4's Reattach of one saved Wait, run with the loading thread's word set to the restore's
//! key and put back afterwards (also when X4 unwinds through it).
use x4::c::{Opaque, Word};
use x4::data::ai_director;
use x4::guard::{self, Flow};
use x4::{Ordering, gate, image, os};

use super::c_api::{ReattachFn, guard_read, lockstep_seed, script_hash};
use super::gaps_count::gap_count;
use super::ordinals_count::ordinal_count;
use super::records_write::{Restore, record_write};
use super::state::STATE;
use super::streams_compute::stream_compute;
use super::types::{DOMAIN, WaitGuard};

/// One restore from the hook: unkeyed when not active, else the keyed path with the thread's word (C's
/// ai_wait_call).
pub fn wait_apply(original: ReattachFn, wait: Opaque, exec: Opaque, value: Opaque, caller: usize) -> u8 {
    if STATE.active.load(Ordering::SeqCst) == 0 {
        return original(wait, exec, value);
    }
    keyed_apply(caller, original, super::c_api::thread_word_now(), wait, exec, value)
}

/// The keyed path: X4's call with the word set to the restore's key when the call is the load importer's, the
/// Wait readable and its owner saved; else X4's call as it is, counted (C's ai_wait_run).
pub fn keyed_apply(
    caller: usize,
    original: ReattachFn,
    rng: Option<Word<u64>>,
    wait: Opaque,
    exec: Opaque,
    value: Opaque,
) -> u8 {
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    if STATE.active.load(Ordering::SeqCst) == 0 || !gate::active() {
        STATE.passed.fetch_add(1, Ordering::SeqCst);
        return original(wait, exec, value);
    }
    if caller != image::address(ai_director::IMPORT_REATTACH_RETURN).value() {
        STATE.foreign.fetch_add(1, Ordering::SeqCst);
        return original(wait, exec, value);
    }
    let mut guard = WaitGuard::new();
    let Some(rng) = rng.filter(|_| guard_read(wait, exec, value, &mut guard)) else {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return original(wait, exec, value);
    };
    let tick = gate::tick();
    if guard.saved == 0 {
        // Never a fabricated key; the gap trace continues behind its natural draws.
        STATE.unmapped.fetch_add(1, Ordering::SeqCst);
        gap_count(tick, rng.get());
        let result = original(wait, exec, value);
        STATE.last.set(rng.get());
        return result;
    }
    let thread = !gate::on_frame_thread();
    if thread {
        STATE.threads.fetch_add(1, Ordering::SeqCst);
    }
    let script = script_hash(&guard.name);
    let stream = stream_compute(script, guard.version, guard.slot, guard.pc);
    let ordinal = ordinal_count(tick, guard.saved, stream, guard.time);
    if ordinal == 0 {
        STATE.table_full.fetch_add(1, Ordering::SeqCst);
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return original(wait, exec, value);
    }
    let natural = rng.get();
    let key = lockstep_seed(DOMAIN, tick, guard.saved, stream, ordinal, guard.time);
    let pre = gap_count(tick, natural);
    let error = os::last_error();
    rng.set(key);
    STATE.keyed.fetch_add(1, Ordering::SeqCst);
    os::set_last_error(error);
    let restore = Restore { script, tick, ordinal, key, natural, exit: natural, pre, thread };
    guard::finally_flow(
        || Flow::Done(original(wait, exec, value)),
        |abnormal| {
            let error = os::last_error();
            let exit = rng.get();
            rng.set(natural);
            if abnormal {
                STATE.failures.fetch_add(1, Ordering::SeqCst);
            } else {
                record_write(&guard, &Restore { exit, ..restore });
            }
            os::set_last_error(error);
        },
    )
}
