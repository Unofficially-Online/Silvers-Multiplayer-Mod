//! Every other object's call (attention_all_apply): the first call of a portable key refreshes at once (its due one
//! step ago), every call draws from (tick, key); objects without a key keep X4's own schedule.
use x4::c::Word;
use x4::data::{component, object as object_fields};
use x4::guard::{self, Flow};
use x4::{Address, CText, Ordering, gate, os};

use super::c_api;
use super::failure_count;
use super::keys_find;
use super::state::STATE;
use super::timer_apply::Original;
use super::types::OBJECTS_DOMAIN;

/// Run X4's timer on `object` at game time `time` with the thread's random word `rng` (None: C's NULL).
pub fn apply(original: Original, object: Address, rng: Option<Word<u64>>, time: f64) {
    let objects = &STATE.objects;
    if objects.tick.get() != gate::tick() {
        objects.tick.set(gate::tick());
        objects.frame_calls.set(0);
        objects.frame_inits.set(0);
    }
    let (runtime, key, klass) = key_resolve(object);
    if key == 0 {
        objects.unmapped_calls.bump();
        keys_find::unmapped_note(runtime);
        original.apply(object);
        return;
    }
    let Some(rng) = rng.filter(|_| time.is_finite()) else {
        objects.stage.set(CText::of(c"tls"));
        failure_count();
        original.apply(object);
        return;
    };
    let Some(first) = keys_find::first_call(key) else {
        objects.stage.set(CText::of(c"table"));
        failure_count();
        original.apply(object);
        return;
    };
    objects.calls.bump();
    objects.frame_calls.bump();
    if first {
        let now = time - c_api::step_dt();
        object.offset(object_fields::ATTENTION_DUE).store_plain::<f64>(now);
        objects.inits.bump();
        objects.frame_inits.bump();
        if objects.first_tick.get() == 0 {
            objects.first_tick.set(gate::tick());
        }
    }
    let saved = rng.get();
    guard::finally_flow(
        || {
            rng.set(c_api::lockstep_seed(OBJECTS_DOMAIN, gate::tick(), key, u64::from(klass), 0, 0));
            original.apply(object);
            Flow::Done(())
        },
        |abnormal| {
            let error = os::last_error();
            rng.set(saved);
            if abnormal {
                STATE.failures.fetch_add(1, Ordering::SeqCst);
            }
            os::set_last_error(error);
        },
    );
}

/// The object's runtime ID (guarded read; C's bytes as read_local left them when unreadable), its portable key
/// (0: none) and the key's class.
fn key_resolve(object: Address) -> (u64, u64, u32) {
    let mut bytes = [0u8; 8];
    let readable = object.offset(component::RUNTIME_ID.offset).read_into(&mut bytes);
    let runtime = u64::from_le_bytes(bytes);
    let mut klass = c_api::world_key_none();
    let key = if readable && runtime != 0 { c_api::world_identity_key(runtime, &mut klass) } else { 0 };
    (runtime, key, klass)
}
