//! The frames: npc_rng's interpreter entry opens one per ExecState run on this thread (enter) and closes it
//! (leave); X4's current ExecState is ours when it is the current frame's and its guard reads the same
//! (current_matches). Frames open in the running session, or before admission when the early predicate says
//! so; a reentry under an early frame out of scope is denied, never exposing the older frame.
use x4::c::refer;
use x4::data::{ai_script_context, cue, scripts};
use x4::{image, os};

use super::c_api;
use super::guards_read::{failure, guard_read, guard_same};
use super::state::STATE;
use super::types::{
    CALLER_AI_DISPATCH, CALLER_IMAGE, CALLER_UNSUPPORTED, DENIED, DEPTH, ENTERED, Frame, NOT_ENTERED,
    OPTION_NPC_DIAG, OVERFLOWED, PHASE_EARLY, PHASE_RUNNING,
};

/// X4's current ExecState (the global), None when unreadable.
pub fn native_current() -> Option<usize> {
    image::read_global::<usize>(&scripts::global::CURRENT_EXEC_STATE)
}

/// The frame at `at` (C's pointer; None for NULL).
pub fn frame_at<'a>(at: *mut Frame) -> Option<&'a Frame> {
    refer(at.cast_const())
}

/// The scope a frame opened now has: PHASE_RUNNING in the running session, PHASE_EARLY before admission when
/// the early predicate answers 1, else 0 (C's npc_provenance_scope_phase).
pub fn scope_phase() -> u32 {
    if c_api::boot_options() & OPTION_NPC_DIAG == 0
        || STATE.enabled.get() == 0
        || c_api::stats_active() == 0
        || os::thread_id() != c_api::ui_thread()
    {
        return 0;
    }
    if c_api::boot_phase() == 3 {
        return PHASE_RUNNING;
    }
    let early = c_api::boot_mode() != 0
        && c_api::boot_phase() == 2
        && c_api::stats_issued() == 0
        && STATE.early_eligible.get().is_some_and(|eligible| eligible() != 0);
    if early { PHASE_EARLY } else { 0 }
}

/// Open the frame at `frame_at` for the run of `exec` from `caller` (C's npc_provenance_enter): ENTERED,
/// NOT_ENTERED out of scope, OVERFLOWED too deep, DENIED under an early frame out of scope.
pub fn enter(frame_at_c: *mut Frame, exec: usize, caller: u64) -> i32 {
    let phase = scope_phase();
    let current = frame_at(c_api::provenance_current());
    // A denied reentry never exposes an older eligible frame, even if a read failure clears meanwhile.
    if c_api::denied_depth() != 0
        || (phase == 0 && current.is_some_and(|c| c.scope_phase.get() == PHASE_EARLY))
    {
        c_api::set_denied_depth(c_api::denied_depth() + 1);
        return DENIED;
    }
    if phase == 0 {
        return NOT_ENTERED;
    }
    if c_api::overflow_depth() != 0 || current.is_some_and(|c| c.depth.get() >= DEPTH) {
        c_api::set_overflow_depth(c_api::overflow_depth() + 1);
        STATE.overflows.bump();
        failure();
        return OVERFLOWED;
    }
    let frame = frame_at(frame_at_c).expect("npc_provenance_frame");
    frame.clear();
    frame.previous.set(c_api::provenance_current());
    frame.caller.set(caller);
    frame.caller_raw.set(caller);
    frame.caller_source.set(if caller != 0 { CALLER_IMAGE } else { CALLER_UNSUPPORTED });
    frame.depth.set(current.map_or(1, |c| c.depth.get() + 1));
    frame.scope_phase.set(phase);
    let mut own = frame.own.get();
    let mut readable = guard_read(exec, &mut own);
    frame.own.set(own);
    if readable {
        match native_current() {
            Some(parent) => frame.native_parent.set(parent),
            None => readable = false,
        }
    }
    frame.readable.set(u32::from(readable));
    if phase == PHASE_EARLY
        && own.tag != ai_script_context::SCRIPT_REF_TYPE
        && own.tag != cue::CONTEXT_REF_TYPE
    {
        frame.readable.set(0);
    }
    if phase == PHASE_RUNNING
        && caller == 0
        && frame.readable.get() != 0
        && own.tag == ai_script_context::SCRIPT_REF_TYPE
    {
        let origin = c_api::origin_consume(exec);
        if origin != 0 {
            frame.caller.set(origin);
            frame.caller_source.set(CALLER_AI_DISPATCH);
        }
    }
    c_api::set_provenance_current(frame_at_c);
    ENTERED
}

/// X4's current ExecState `native` is the one our current frame brackets (C's
/// npc_provenance_current_matches). False means not covered, not that X4 runs nothing.
pub fn current_matches(native: usize) -> bool {
    if c_api::overflow_depth() != 0 || c_api::denied_depth() != 0 {
        return false;
    }
    let Some(current) = frame_at(c_api::provenance_current()) else {
        return false;
    };
    current.readable.get() != 0
        && current.scope_phase.get() != 0
        && scope_phase() == current.scope_phase.get()
        && current.own.get().exec == native
        && guard_same(&current.own.get())
}

/// Close the frame at `frame_at_c` that enter answered `entered` for (C's npc_provenance_leave); a frame not
/// current, or X4's current ExecState not the one it began under, is a failure.
pub fn leave(frame_at_c: *mut Frame, entered: i32) {
    if entered == DENIED {
        if c_api::denied_depth() != 0 {
            c_api::set_denied_depth(c_api::denied_depth() - 1);
        } else {
            failure();
        }
        return;
    }
    if entered == OVERFLOWED {
        if c_api::overflow_depth() != 0 {
            c_api::set_overflow_depth(c_api::overflow_depth() - 1);
        } else {
            failure();
        }
        return;
    }
    if entered == NOT_ENTERED {
        return;
    }
    let frame = frame_at(frame_at_c).expect("npc_provenance_frame");
    if c_api::provenance_current() != frame_at_c || native_current() != Some(frame.native_parent.get()) {
        failure();
    }
    c_api::set_provenance_current(frame.previous.get());
}
