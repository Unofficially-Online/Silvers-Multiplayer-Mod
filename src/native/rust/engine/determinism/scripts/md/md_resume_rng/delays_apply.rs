//! The keyed call: X4's re-evaluation of one saved cue delay, run with the drawing thread's word set to the
//! draw's key and put back afterwards (also when X4 unwinds through it).
use core::cell::Cell;

use x4::c::{Opaque, Word};
use x4::data::cue;
use x4::guard::{self, Flow};
use x4::{Address, Ordering, gate, image, os};

use super::c_api::{lockstep_seed, script_rng_md};
use super::ordinals_count::ordinal_count;
use super::records_write::{Draw, record_write};
use super::state::STATE;
use super::types::{DOMAIN, EvaluateFn, Identity, REASON_OK, REASON_UNNAMED, REASON_UNREADABLE};

/// One delay evaluation: keyed when it is the load's and the cue readable, else X4's (C's md_resume_run).
pub fn delay_apply(
    back: usize,
    original: EvaluateFn,
    rng: Option<Word<u64>>,
    instance: Opaque,
    slot: u64,
) -> f64 {
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    if back != image::address(cue::proposed::rva::RESUME_AFTER_LOAD_EVALUATE_DELAY_RETURN).value() {
        STATE.foreign.fetch_add(1, Ordering::SeqCst);
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return original(instance, slot);
    }
    if STATE.active.load(Ordering::SeqCst) == 0 || !gate::active() {
        STATE.passed.fetch_add(1, Ordering::SeqCst);
        return original(instance, slot);
    }
    let mut id = Identity::of_cue(instance.value());
    let why = if rng.is_some() { script_rng_md(&mut id) } else { REASON_UNREADABLE };
    // C reads the activation time only once the cue is named or refused.
    let activation = if why == REASON_OK || why == REASON_UNNAMED {
        Address::new(instance.value()).offset(cue::ACTIVATION).read::<u64>()
    } else {
        None
    };
    let (Some(rng), Some(activation)) = (rng, activation) else {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return original(instance, slot);
    };
    let unnamed = why == REASON_UNNAMED;
    let thread = !gate::on_frame_thread();
    if unnamed {
        id.owner = 0;
        id.name[0] = 0;
        STATE.unnamed.fetch_add(1, Ordering::SeqCst);
    }
    if thread {
        STATE.threads.fetch_add(1, Ordering::SeqCst);
    }
    let tick = gate::tick();
    let ordinal = ordinal_count(tick, id.owner, slot, activation);
    if ordinal == 0 {
        STATE.table_full.fetch_add(1, Ordering::SeqCst);
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return original(instance, slot);
    }
    let key = lockstep_seed(DOMAIN, tick, id.owner, slot, ordinal, activation);
    let natural = rng.get();
    let delay = Cell::new(0.0_f64);
    let error = os::last_error();
    rng.set(key);
    STATE.keyed.fetch_add(1, Ordering::SeqCst);
    os::set_last_error(error);
    guard::finally_flow(
        || {
            delay.set(original(instance, slot));
            Flow::Done(())
        },
        |abnormal| {
            let error = os::last_error();
            let exit = rng.get();
            rng.set(natural);
            if abnormal {
                STATE.failures.fetch_add(1, Ordering::SeqCst);
            } else {
                let draw = Draw {
                    tick,
                    slot,
                    activation,
                    ordinal,
                    key,
                    natural,
                    exit,
                    delay: delay.get(),
                    unnamed,
                    thread,
                };
                record_write(&id, &draw);
            }
            os::set_last_error(error);
        },
    );
    delay.get()
}
