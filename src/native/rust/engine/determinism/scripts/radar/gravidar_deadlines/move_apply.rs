//! The Move hook's body: a field sector's first Move zeroes its deadline, and a due low-attention pass draws from
//! a word keyed by tick and sector, the thread's word restored after it (C: gdl_run).
use x4::c::Opaque;
use x4::data::{component, sector, thread_state};
use x4::guard::{self, Flow};
use x4::{Address, Ordering, os};

use super::c_api::{self, MoveFn};
use super::sectors_find::{first_move, roll};
use super::state::{STATE, now_update, stage};
use super::types::{BOOT_PHASE_ADMITTED, DOMAIN, LOW_PASS_SECONDS};

/// A failed read: counted (the gate stops), X4's Move unscoped.
fn read_failed(original: MoveFn, object: Opaque) {
    stage(c"read");
    STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
    original(object);
}

/// X4's Move on a keyed word, the thread's word and last error restored whatever happens inside.
fn keyed_move(original: MoveFn, object: Opaque, rng: Address, natural: u64, key_tick: (u64, u64)) {
    let (key, tick) = key_tick;
    let error = os::last_error();
    rng.store_plain::<u64>(c_api::lockstep_seed(DOMAIN, tick, key, 0, 0, 0));
    STATE.counts.keyed.fetch_add(1, Ordering::SeqCst);
    now_update(|now| now.keyed += 1);
    os::set_last_error(error);
    STATE.depth.set(STATE.depth.get() + 1);
    guard::finally_flow(
        || {
            original(object);
            Flow::Done(())
        },
        |abnormal| {
            let error = os::last_error();
            STATE.depth.set(STATE.depth.get() - 1);
            rng.store_plain::<u64>(natural);
            if abnormal {
                stage(c"unwind");
                STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
            }
            os::set_last_error(error);
        },
    );
}

/// Whether the hook passes the Move to X4 unscoped (not active, another thread, nested); counted.
fn unscoped(original: MoveFn, object: Opaque) -> bool {
    let counts = &STATE.counts;
    if STATE.active.load(Ordering::SeqCst) == 0
        || c_api::stats_active() == 0
        || c_api::boot_phase() != BOOT_PHASE_ADMITTED
    {
        counts.passed.fetch_add(1, Ordering::SeqCst);
    } else if os::thread_id() != c_api::ui_thread() {
        counts.threads.fetch_add(1, Ordering::SeqCst);
    } else if STATE.depth.get() != 0 {
        counts.nested.fetch_add(1, Ordering::SeqCst);
    } else {
        return false;
    }
    original(object);
    true
}

/// The sector's runtime ID when it has a Gravidar field and the thread is set up; None after a failed read
/// (counted, Move run) or for a sector without a field (Move run).
fn field_sector(original: MoveFn, tls: Address, sector: Address, object: Opaque) -> Option<u64> {
    let ready = if tls.is_null() { None } else { c_api::read_u8(tls.offset(thread_state::INITIALIZED)) };
    let runtime = match ready {
        Some(ready) if ready != 0 => c_api::read_u64(sector.offset(component::RUNTIME_ID.offset)),
        _ => None,
    };
    let field = match runtime {
        Some(runtime) if runtime != 0 => c_api::read_u8(sector.offset(sector::HAS_GRAVIDAR_FIELD)),
        _ => None,
    };
    let (Some(runtime), Some(field)) = (runtime, field) else {
        read_failed(original, object);
        return None;
    };
    if field == 0 {
        original(object); // no field: no factor pass, no draw
        return None;
    }
    Some(runtime)
}

/// Record a pass that set a new deadline (`after`) in the counters and this tick's tally.
fn pass_count(after: f64, now: f64, key: u64, scoped: bool) {
    let counts = &STATE.counts;
    counts.passes.fetch_add(1, Ordering::SeqCst);
    now_update(|tally| tally.passes += 1);
    let low = after - now >= LOW_PASS_SECONDS;
    if low {
        counts.low.fetch_add(1, Ordering::SeqCst);
    } else {
        counts.high.fetch_add(1, Ordering::SeqCst);
    }
    if after - now >= LOW_PASS_SECONDS && !scoped && key != 0 {
        counts.unscoped.fetch_add(1, Ordering::SeqCst);
    }
    let mixed = c_api::lockstep_mix(key ^ c_api::lockstep_mix(after.to_bits()));
    now_update(|tally| tally.dueset = tally.dueset.wrapping_add(mixed));
}

/// Run X4's Move `original` of sector `object` on the thread whose X4 block is `tls` (C: gdl_run).
pub fn run(original: MoveFn, tls: Address, object: Opaque) {
    STATE.counts.calls.fetch_add(1, Ordering::SeqCst);
    if unscoped(original, object) {
        return;
    }
    let sector = Address::new(object.value());
    let Some(runtime) = field_sector(original, tls, sector, object) else {
        return;
    };
    STATE.counts.fields.fetch_add(1, Ordering::SeqCst);
    let first = first_move(runtime);
    if first < 0 {
        stage(c"table");
        STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
        original(object);
        return;
    }
    let due_at = sector.offset(sector::RADAR_FACTOR_DUE);
    let reads = c_api::read_f64(due_at).and_then(|due| {
        let now = c_api::read_f64(tls.offset(thread_state::GAME_TIME))?;
        let attention = c_api::read_i32(sector.offset(component::ATTENTION.offset))?;
        Some((due, now, attention))
    });
    let Some((mut due, now, attention)) = reads else {
        return read_failed(original, object);
    };
    if first != 0 {
        STATE.counts.first.fetch_add(1, Ordering::SeqCst);
        if due.to_bits() != 0 {
            due_at.store_plain::<f64>(0.0);
            due = 0.0;
            STATE.counts.rebased.fetch_add(1, Ordering::SeqCst);
        }
    }
    let tick = c_api::stats_issued();
    roll(tick);
    now_update(|tally| tally.calls += 1);
    due_pass(original, object, tls, (sector, runtime, attention), (due, now, tick));
}

/// X4's own test (comisd due, now; jae): not due, no pass; else the pass, keyed below full attention.
fn due_pass(original: MoveFn, object: Opaque, tls: Address, of: (Address, u64, i32), times: (f64, f64, u64)) {
    let (sector, runtime, attention) = of;
    let (due, now, tick) = times;
    if due >= now {
        original(object);
        return;
    }
    STATE.counts.due.fetch_add(1, Ordering::SeqCst);
    let key = c_api::saved_with(runtime);
    let rng = tls.offset(thread_state::RNG_STATE);
    let natural = rng.load_plain::<u64>();
    let mut scoped = false;
    if attention >= sector::proposed::MOVE_FULL_ATTENTION {
        STATE.counts.native.fetch_add(1, Ordering::SeqCst);
        original(object);
    } else if key == 0 {
        STATE.counts.unmapped.fetch_add(1, Ordering::SeqCst);
        original(object);
    } else {
        scoped = true;
        keyed_move(original, object, rng, natural, (key, tick));
    }
    let Some(after) = c_api::read_f64(sector.offset(sector::RADAR_FACTOR_DUE)) else {
        stage(c"read");
        STATE.counts.failures.fetch_add(1, Ordering::SeqCst);
        return;
    };
    if after.to_bits() == due.to_bits() {
        return;
    }
    pass_count(after, now, key, scoped);
}
