//! One battle fixture actor's call: the random word seeded from (tick, actor, call number) and put back after,
//! the object's due and level sampled around it (attention_execute).
use x4::c::Word;
use x4::data::{component, object as object_fields};
use x4::guard::{self, Flow};
use x4::{Address, Ordering, gate, os};

use super::c_api;
use super::state::STATE;
use super::timer_apply::Original;
use super::types::{FIXTURE_DOMAIN, Sample};

/// Run X4's timer for fixture actor `actor` (1-based) on `object` at game time `time`, recording into `sample`.
/// `rng` is the thread's random word (None: C's NULL; then nothing is seeded).
pub fn execute(
    original: Original,
    sample: &Sample,
    actor: u32,
    rng: Option<Word<u64>>,
    object: Address,
    time: f64,
) {
    let due = object.offset(object_fields::ATTENTION_DUE);
    let level = object.offset(component::ATTENTION.offset);
    let saved = rng.map_or(0, Word::get);
    sample.initialized.set(0);
    sample.due_before.set(due.load_plain::<u64>());
    sample.level_before.set(level.load_plain::<u32>());
    let index = actor as usize - 1;
    if STATE.entry.initial.is_set() && STATE.fixture.initialized.at(index) == 0 {
        due.store_plain::<f64>(time - c_api::step_dt());
        STATE.fixture.initialized.set_at(index, 1);
        sample.initialized.set(1);
        STATE.fixture.inits.bump();
    }
    let restore_rng = STATE.entry.seeded.is_set() && rng.is_some();
    guard::finally_flow(
        || {
            if restore_rng && let Some(word) = rng {
                word.set(c_api::actor_seed(FIXTURE_DOMAIN, gate::tick(), actor, 0, sample.calls.get(), 0));
            }
            sample.before.set(rng.map_or(0, Word::get));
            original.apply(object);
            sample.after.set(rng.map_or(0, Word::get));
            Flow::Done(())
        },
        |abnormal| {
            let error = os::last_error();
            if restore_rng && let Some(word) = rng {
                word.set(saved);
            }
            if abnormal {
                STATE.failures.fetch_add(1, Ordering::SeqCst);
            }
            os::set_last_error(error);
        },
    );
    sample.due_after.set(due.load_plain::<u64>());
    sample.level_after.set(level.load_plain::<u32>());
}
