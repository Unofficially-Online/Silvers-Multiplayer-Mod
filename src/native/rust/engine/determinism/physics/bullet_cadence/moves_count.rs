//! Counting around each Move: the bullet module's wrapper samples the bullet's test times before X4's Move and
//! classifies what UpdateFlight left behind after it (C's bullet_cadence_enter, _enter_tls, _leave, _roll).
//! MoveWorker threads; the counters are plain, as C's.
use core::sync::atomic::Ordering;

use x4::data::{bullet, thread_state};
use x4::{Address, gate, tls};

use super::state::STATE;
use super::types::Sample;

/// The frame counters start again when a new admitted frame began (C's bullet_cadence_roll).
fn frame_roll() {
    if STATE.tick.get() == gate::tick() {
        return;
    }
    STATE.tick.set(gate::tick());
    for counts in &STATE.frame {
        counts.clear();
    }
}

/// Before X4's Move, from this thread's X4 block (TLS slot 0; NULL without a slot array) (C's
/// bullet_cadence_enter).
pub fn sample_take(bullet: Address, sample: &Sample) {
    sample_take_at(bullet, sample, tls::x4_block());
}

/// Before X4's Move: the frame's time from the thread block `block`, the bullet's next and last test times, in
/// that order; any unreadable one is counted and leaves the sample invalid (C's bullet_cadence_enter_tls).
pub fn sample_take_at(bullet: Address, sample: &Sample, block: Address) {
    sample.valid.set(0);
    // C's InterlockedCompareExchange(&active, 0, 0) as a read.
    if STATE.active.load(Ordering::SeqCst) == 0 {
        return;
    }
    if block.is_null() {
        STATE.unreadable.bump();
        return;
    }
    let Some(now) = block.offset(thread_state::GAME_TIME).read::<f64>() else {
        STATE.unreadable.bump();
        return;
    };
    sample.now.set(now);
    let Some(next) = bullet.offset(bullet::NEXT_TEST_TIME).read::<f64>() else {
        STATE.unreadable.bump();
        return;
    };
    sample.next.set(next);
    let Some(last) = bullet.offset(bullet::LAST_TEST_TIME).read::<f64>() else {
        STATE.unreadable.bump();
        return;
    };
    sample.last.set(last);
    sample.valid.set(1);
}

/// After X4's Move: counts the Move, and a hit test when one was due and stamped this frame's time as its last;
/// the test's next one in the same frame or later (C's bullet_cadence_leave). `other`: not a fixture-gun bullet.
pub fn sample_count(bullet: Address, sample: &Sample, other: u32) {
    if sample.valid.get() == 0 {
        return;
    }
    let k = usize::from(other != 0);
    frame_roll();
    STATE.frame[k].moves.bump();
    STATE.total[k].moves.bump();
    let Some(last) = bullet.offset(bullet::LAST_TEST_TIME).read::<f64>() else {
        STATE.unreadable.bump();
        return;
    };
    let Some(next) = bullet.offset(bullet::NEXT_TEST_TIME).read::<f64>() else {
        STATE.unreadable.bump();
        return;
    };
    let now = sample.now.get();
    // C's `!(c->next <= c->now) || last != c->now || c->last == c->now`: a NaN anywhere is no test.
    let was_due = sample.next.get() <= now;
    if !was_due || last != now || sample.last.get() == now {
        return;
    }
    STATE.frame[k].tested.bump();
    STATE.total[k].tested.bump();
    let due_again = next <= now;
    if due_again {
        STATE.frame[k].same_frame.bump();
        STATE.total[k].same_frame.bump();
    } else {
        STATE.frame[k].later.bump();
        STATE.total[k].later.bump();
        if STATE.first_later.get() == 0 {
            STATE.first_later.set(gate::tick());
        }
    }
}
