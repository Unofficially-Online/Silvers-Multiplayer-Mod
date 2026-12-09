//! The evidence of one keyed restore: the sums, the script's name and one ring row.
use x4::data::ai_script_context;
use x4::{Address, Ordering};

use super::c_api::{mix, rng_steps};
use super::names_set::name_set;
use super::state::STATE;
use super::types::{DRAW_SPREAD, RING, UNKNOWN_STEPS, WaitGuard};

/// What one keyed restore leaves besides the guard.
pub struct Restore {
    /// The script name's hash.
    pub script: u64,
    /// The tick.
    pub tick: u64,
    /// The ordinal of (owner, stream, start) in the tick.
    pub ordinal: u64,
    /// The key the word was set to.
    pub key: u64,
    /// The thread's word before the call.
    pub natural: u64,
    /// The word when X4's call returned.
    pub exit: u64,
    /// Steps since the thread's previous restore in the tick.
    pub pre: u32,
    /// The restore ran off the frame thread.
    pub thread: bool,
}

/// Count the restore's draws and wake deadline into the sums, keep the script's name and write the next ring
/// row (C's ai_wait_record).
pub fn record_write(guard: &WaitGuard, restore: &Restore) {
    let draws = rng_steps(restore.key, restore.exit);
    let wake = Address::new(guard.context).offset(ai_script_context::WAKE_TIME).read::<u64>();
    if wake.is_none() {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
    }
    let due = wake.unwrap_or(0);
    if draws == UNKNOWN_STEPS {
        STATE.draws_unknown.fetch_add(1, Ordering::SeqCst);
    } else {
        STATE.draws.set(STATE.draws.get().wrapping_add(u64::from(draws)));
        if draws == 0 {
            STATE.nodraw.fetch_add(1, Ordering::SeqCst);
        }
    }
    let key = restore.key;
    STATE.keyset.set(STATE.keyset.get().wrapping_add(mix(key)));
    STATE
        .drawset
        .set(STATE.drawset.get().wrapping_add(mix(key ^ u64::from(draws).wrapping_mul(DRAW_SPREAD))));
    STATE.dueset.set(STATE.dueset.get().wrapping_add(mix(key ^ mix(due))));
    name_set(restore.script, guard.name_bytes());
    let index = STATE.cursor.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.ring[(index as u64 % RING as u64) as usize];
    row.tick.set(restore.tick);
    row.owner.set(guard.saved);
    row.script.set(restore.script);
    row.slot.set(guard.slot);
    row.pc.set(guard.pc);
    row.start.set(guard.time);
    row.ordinal.set(restore.ordinal);
    row.key.set(key);
    row.natural.set(restore.natural);
    row.exit.set(restore.exit);
    row.due.set(due);
    row.version.set(guard.version);
    row.draws.set(draws);
    row.pre.set(restore.pre);
    row.thread.set(u8::from(restore.thread));
}
