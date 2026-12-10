//! The scope around Generate (C's spawn_rng_begin and spawn_rng_end): the thread's word set from the caller's
//! explicit generator state ('key') for the call and put back after, also when Generate unwinds; one ring row per
//! closed scope.
use x4::{Address, Ordering, gate, lockstep};

use super::c_api;
use super::state::STATE;
use super::types::{CallRow, DOMAIN, KEY, PHASE_ADMITTED, RING, Scope};

/// Opens a scope for the explicit state at `state_pointer`; the scope (zeroed when it does not apply) and whether
/// it applies.
pub fn begin(state_pointer: usize) -> (bool, Scope) {
    let mut scope = Scope::ZERO;
    if STATE.active.load(Ordering::SeqCst) == 0 {
        return (false, scope);
    }
    STATE.calls.fetch_add(1, Ordering::SeqCst);
    if gate::boot_phase() < PHASE_ADMITTED {
        STATE.boot_calls.fetch_add(1, Ordering::SeqCst);
    }
    if state_pointer == 0 {
        STATE.null.fetch_add(1, Ordering::SeqCst);
        return (false, scope);
    }
    let word = c_api::thread_word();
    let Some(state) = c_api::read_word(Address::new(state_pointer)) else {
        STATE.unreadable.fetch_add(1, Ordering::SeqCst);
        return (false, scope);
    };
    let Some(word) = word else {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        return (false, scope);
    };
    scope.word = c_api::word_address(word);
    scope.saved = word.get();
    scope.state = state;
    scope.key = lockstep::seed(DOMAIN, state, 0, 0, 0, 0);
    scope.at = state_pointer;
    scope.tick = gate::tick();
    scope.phase = gate::boot_phase() as u32;
    scope.ui = u32::from(gate::on_frame_thread());
    if STATE.mode.get() == KEY {
        word.set(scope.key);
        STATE.keyed.fetch_add(1, Ordering::SeqCst);
    }
    scope.entry = word.get();
    scope.active = 1;
    (true, scope)
}

/// Closes an open scope: the caller's word back ('key'), an unwind counted, one ring row.
pub fn end(scope: &mut Scope, normal: bool) {
    if scope.active == 0 {
        return;
    }
    let word = c_api::word_at(scope.word);
    let exit = word.get();
    if STATE.mode.get() == KEY {
        word.set(scope.saved);
    }
    if !normal {
        STATE.failures.fetch_add(1, Ordering::SeqCst);
    }
    let index = STATE.cursor.fetch_add(1, Ordering::SeqCst);
    let row = CallRow {
        tick: scope.tick,
        state: scope.state,
        key: scope.key,
        caller: scope.saved,
        entry: scope.entry,
        exit,
        draws: c_api::steps(scope.entry, exit),
        phase: scope.phase,
        ui: scope.ui,
        normal: u32::from(normal),
        mode: STATE.mode.get() as u32,
        pad: 0,
        site: scope.site,
        chain: scope.chain,
        at: scope.at,
    };
    STATE.ring.set_at((index as u64 % RING as u64) as usize, row);
    scope.active = 0;
}
