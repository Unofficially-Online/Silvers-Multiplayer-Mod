//! The keyed call (C's eco_word, eco_fail and eco_entry): X4's schedule at the import runs on a word keyed by the
//! container's saved ID (or its import order) and its last run; the thread's word comes back, even when it unwinds.
use x4::c::{Opaque, Word};
use x4::data::component;
use x4::data::container::NEXT_ECONOMY_RUN;
use x4::guard::{self, Flow};
use x4::{Address, CText, Ordering, gate, lockstep, os, tls};

use super::c_api;
use super::state::STATE;
use super::types::{DOMAIN, ScheduleFn, UNMAPPED};

/// X4's schedule, or the test's stand-in.
fn schedule() -> ScheduleFn {
    STATE.native.get().unwrap_or_else(c_api::x4_schedule)
}

/// The thread's RNG word; a test's own when set; None when the thread has none.
fn word() -> Option<Word<u64>> {
    match STATE.word_fn.get() {
        Some(word_fn) => Word::from_c(word_fn()),
        None => Word::at(tls::random_word_address()),
    }
}

/// One failure: the stage says why (C's eco_fail).
pub fn fail(why: CText) {
    STATE.stage.set(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}

/// C's InterlockedIncrement64: the new count.
fn increment(counter: &x4::AtomicI64) -> i64 {
    counter.fetch_add(1, Ordering::SeqCst).wrapping_add(1)
}

/// The container's runtime ID; None when unreadable or 0.
fn runtime_id(container: Opaque) -> Option<u64> {
    if container.value() == 0 {
        return None;
    }
    Address::new(container.value()).offset(component::RUNTIME_ID.offset).read::<u64>().filter(|&id| id != 0)
}

/// X4's import calls this with the container and its last economy run.
pub fn entry(container: Opaque, last: f64) {
    let native = schedule();
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    let rng = word();
    let bits = last.to_bits();
    let runtime = rng.and_then(|_| runtime_id(container));
    let (Some(rng), Some(runtime)) = (rng, runtime) else {
        fail(CText::of(c"unreadable"));
        native(container, last);
        return;
    };
    if !gate::on_frame_thread() {
        STATE.threads.fetch_add(1, Ordering::SeqCst);
    }
    let saved = c_api::world_identity_lookup(runtime);
    let owner = if saved != 0 { saved } else { UNMAPPED };
    let ordinal = if saved != 0 { 0 } else { increment(&STATE.unmapped) as u64 };
    let key = lockstep::seed(DOMAIN, gate::tick(), owner, bits, ordinal, 0);
    let natural = rng.get();
    let error = os::last_error();
    rng.set(key);
    os::set_last_error(error);
    let exit = guard::finally_flow(
        || {
            native(container, last);
            Flow::Done(rng.get())
        },
        |abnormal| {
            let error = os::last_error();
            rng.set(natural);
            if abnormal {
                fail(CText::of(c"unwound"));
            }
            os::set_last_error(error);
        },
    );
    let Some(next) = Address::new(container.value()).offset(NEXT_ECONOMY_RUN).read::<u64>() else {
        fail(CText::of(c"schedule"));
        return;
    };
    let steps = c_api::script_rng_steps(key, exit);
    STATE.keyed.fetch_add(1, Ordering::SeqCst);
    let drawn = if steps == u32::MAX { 0 } else { u64::from(steps) };
    STATE.draws.set(STATE.draws.get().wrapping_add(drawn));
    STATE.keyset.set(STATE.keyset.get().wrapping_add(lockstep::mix(key)));
    STATE.nextset.set(STATE.nextset.get().wrapping_add(lockstep::mix(owner ^ lockstep::mix(next ^ ordinal))));
}
