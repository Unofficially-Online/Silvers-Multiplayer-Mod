//! The excluded experiment: in a running session on the UI thread, a named MD execution runs on a keyed RNG word
//! (cue, program, position and its call in the tick), recorded with the words before, during and after; the
//! thread's word is put back after the run (C's npc_exec_observe, npc_exec_selected).
use core::ffi::c_char;

use x4::c::{Opaque, Word, refer};
use x4::data::exec_state;
use x4::{Address, os};

use super::c_api::{self, ExecFn, RunFn};
use super::keys_find::{cue_copy, key_find};
use super::state::STATE;
use super::types::{
    CUE_TEXT, DEPTH_MAX, ExecSample, LIMIT, NAMED_FOREIGN, OPTION_NPC_RNG, PC_LIMIT, PHASE_RUNNING,
    RUN_THUNK, SEED_DOMAIN,
};

/// Row `index` as C's pointer (npc_exec_current; npc_speak and npc_enqueue follow it).
fn row_pointer(index: usize) -> *mut ExecSample {
    STATE.samples.as_ptr().cast::<ExecSample>().wrapping_add(index)
}

/// X4's interpreter through the slot's copied prologue: through the experiment when its option is on (C's
/// npc_exec_selected, the `selected` npc_exec_run hands the entry).
pub extern "C" fn run_selected(exec: Opaque) {
    let original: RunFn = RUN_THUNK.original::<RunFn>().expect("npc_rng thunk slot 1088");
    if c_api::boot_options() & OPTION_NPC_RNG != 0 {
        observe(Some(original), exec, Word::at(c_api::interrupt_rng()));
    } else {
        original(exec);
    }
}

/// X4's run `original` of `exec`, keyed when it is a named execution of a running session on the UI thread (C's
/// npc_exec_observe); every refusal counts as an interrupt failure and runs X4 unkeyed.
pub fn observe(original: ExecFn, exec: Opaque, rng: Option<Word<u64>>) {
    if c_api::stats_active() == 0
        || c_api::boot_phase() != PHASE_RUNNING
        || os::thread_id() != c_api::ui_thread()
    {
        c_api::exec_call(original, exec);
        return;
    }
    let mut cue = [0 as c_char; CUE_TEXT];
    let named = c_api::npc_cue_name(exec, &mut cue);
    if named == NAMED_FOREIGN {
        c_api::exec_call(original, exec);
        return;
    }
    let Some((word, program, pc)) = keyable(named, rng, exec) else {
        c_api::failures_bump();
        c_api::exec_call(original, exec);
        return;
    };
    let Some(key_index) = key_find(&cue, program, pc) else {
        c_api::failures_bump();
        c_api::exec_call(original, exec);
        return;
    };
    let issued = c_api::stats_issued();
    let mut key = STATE.keys.at(key_index);
    if key.tick != issued {
        key.tick = issued;
        key.calls = 0;
    }
    key.calls += 1;
    STATE.keys.set_at(key_index, key);
    run_keyed(original, exec, word, &cue, key.key, key.calls, program, pc);
}

/// The run's RNG word, program shape and position when it can be keyed (C's chain of checks before the key).
fn keyable(named: i32, rng: Option<Word<u64>>, exec: Opaque) -> Option<(Word<u64>, u64, u64)> {
    if named == 0 {
        return None;
    }
    let word = rng?;
    if STATE.count.get() as usize == LIMIT {
        return None;
    }
    let program = c_api::program_hash(exec)?;
    let pc = Address::new(exec.value()).offset(exec_state::PROGRAM_COUNTER).read::<u64>()?;
    (pc < PC_LIMIT).then_some((word, program, pc))
}

/// The row of a keyed run, the run on its keyed word, the thread's word put back.
#[allow(clippy::too_many_arguments)]
fn run_keyed(
    original: ExecFn,
    exec: Opaque,
    word: Word<u64>,
    cue: &[c_char; CUE_TEXT],
    key: u64,
    call: u64,
    program: u64,
    pc: u64,
) {
    let index = STATE.count.get() as usize;
    STATE.count.set(STATE.count.get() + 1);
    let mut s = ExecSample::ZERO;
    s.tick = c_api::stats_issued();
    STATE.calls.set(STATE.calls.get() + 1);
    s.ordinal = STATE.calls.get();
    s.key = key;
    s.call = call;
    s.program = program;
    s.pc = pc;
    cue_copy(&mut s.cue, cue);
    let previous = STATE.current.get();
    let enclosing = refer(previous.cast_const()).copied();
    s.parent = enclosing.map_or(0, |row| row.ordinal);
    s.depth = enclosing.map_or(1, |row| row.depth + 1);
    if s.depth > DEPTH_MAX {
        c_api::failures_bump();
    }
    s.before = word.get();
    s.scoped = c_api::lockstep_seed(SEED_DOMAIN, s.tick, s.key, s.program, s.call, s.pc);
    STATE.samples.set_at(index, s);
    STATE.current.set(row_pointer(index));
    word.set(s.scoped);
    c_api::exec_call(original, exec);
    let mut s = STATE.samples.at(index);
    s.after = word.get();
    word.set(s.before);
    s.restored = word.get();
    STATE.samples.set_at(index, s);
    STATE.current.set(previous);
}
