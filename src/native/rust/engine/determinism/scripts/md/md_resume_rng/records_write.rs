//! The evidence of one keyed draw: the sums and one ring row.
use x4::Ordering;

use super::c_api::{mix, rng_steps};
use super::state::STATE;
use super::types::{DRAW_SPREAD, Identity, RING, UNKNOWN_STEPS};

/// What one keyed draw leaves besides the cue's identity.
pub struct Draw {
    /// The tick.
    pub tick: u64,
    /// The delay slot.
    pub slot: u64,
    /// The saved activation time's bits.
    pub activation: u64,
    /// The ordinal of (owner, slot, activation) in the tick.
    pub ordinal: u64,
    /// The key the word was set to.
    pub key: u64,
    /// The thread's word before the call.
    pub natural: u64,
    /// The word when X4's call returned.
    pub exit: u64,
    /// The delay X4's evaluator returned.
    pub delay: f64,
    /// The cue's path was refused.
    pub unnamed: bool,
    /// The draw ran off the frame thread.
    pub thread: bool,
}

/// Count the draw's steps and delay into the sums and write the next ring row (C's md_resume_record).
pub fn record_write(id: &Identity, draw: &Draw) {
    let draws = rng_steps(draw.key, draw.exit);
    let bits = draw.delay.to_bits();
    if draws == UNKNOWN_STEPS {
        STATE.draws_unknown.fetch_add(1, Ordering::SeqCst);
    } else {
        STATE.draws.set(STATE.draws.get().wrapping_add(u64::from(draws)));
    }
    let key = draw.key;
    STATE.keyset.set(STATE.keyset.get().wrapping_add(mix(key)));
    STATE
        .drawset
        .set(STATE.drawset.get().wrapping_add(mix(key ^ u64::from(draws).wrapping_mul(DRAW_SPREAD))));
    STATE.delayset.set(STATE.delayset.get().wrapping_add(mix(key ^ mix(bits))));
    let index = STATE.cursor.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.ring[(index as u64 % RING as u64) as usize];
    row.tick.set(draw.tick);
    row.owner.set(id.owner);
    row.slot.set(draw.slot);
    row.activation.set(draw.activation);
    row.ordinal.set(draw.ordinal);
    row.key.set(key);
    row.natural.set(draw.natural);
    row.exit.set(draw.exit);
    row.delay.set(bits);
    row.draws.set(draws);
    row.unnamed.set(u8::from(draw.unnamed));
    row.thread.set(u8::from(draw.thread));
    row.name.set(id.name);
}
