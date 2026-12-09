//! One call of X4's feedback worker: text on the input's own client only; never a voice line in a session. The
//! kept C entry (c_kept.h) found the entry it returns to and that entry's caller.
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::input_feedback_manager;

use super::c_api::{self, WorkerFn};
use super::owner_find::owner;
use super::rows_write::{Call, row};
use super::state::STATE;
use super::types::{KIND_HELD, KIND_OWN, KIND_PASSED, STATE_TEXT_AND_VOICE, STATE_VOICE, VOICE_SPOKEN};

/// The worker's arguments as X4 passed them.
#[derive(Clone, Copy)]
pub struct Arguments {
    /// The feedback manager.
    pub manager: Address,
    /// The line.
    pub line: i32,
    /// The text option.
    pub text: i32,
    /// The voice option.
    pub voice: i32,
    /// The notice's data.
    pub data: Address,
    /// The notice's value.
    pub value: f32,
}

/// The call: X4's worker with the text held on other clients and the voice off in a session (C: ifb_dispatch).
pub fn dispatch(site: usize, caller: usize, call: Arguments) {
    let original: WorkerFn = match STATE.original_test.get() {
        Some(test) => test,
        None => c_api::trampoline(),
    };
    let state = if call.manager.is_null() {
        0
    } else {
        call.manager.offset(input_feedback_manager::proposed::STATE).read::<u32>().unwrap_or(0)
    };
    let owner_slot = owner();
    let session = x4::gate::active();
    if session
        && call.line != 0
        && call.voice == VOICE_SPOKEN
        && (state == STATE_VOICE || state == STATE_TEXT_AND_VOICE)
    {
        STATE.voiced.fetch_add(1, Ordering::SeqCst); // left out
    }
    let voice = if session { 0 } else { call.voice };
    if owner_slot == 0 {
        STATE.passed.fetch_add(1, Ordering::SeqCst);
        if session && x4::gate::on_frame_thread() {
            let passed = Call {
                site,
                caller,
                owner: 0,
                kind: KIND_PASSED,
                line: call.line,
                text: call.text,
                voice: call.voice,
                state,
                drew: false,
            };
            row(&passed);
        }
        c_api::call_worker(original, Arguments { voice, ..call });
        return;
    }
    let own = match c_api::own_slot() {
        0 => 1,
        slot => slot,
    };
    let held = owner_slot != own || c_api::catching_up();
    let word = c_api::thread_word();
    let before = word.map_or(0, |found| found.get());
    let outer = c_api::input_owner();
    c_api::set_input_owner(owner_slot); // the voice line's speaker: the input's player's
    c_api::call_worker(original, Arguments { text: if held { 0 } else { call.text }, voice, ..call });
    c_api::set_input_owner(outer);
    let drew = word.is_some_and(|found| found.get() != before);
    if drew {
        STATE.drew.fetch_add(1, Ordering::SeqCst);
    }
    (if held { &STATE.held } else { &STATE.own }).fetch_add(1, Ordering::SeqCst);
    let kept = Call {
        site,
        caller,
        owner: owner_slot,
        kind: if held { KIND_HELD } else { KIND_OWN },
        line: call.line,
        text: call.text,
        voice: call.voice,
        state,
        drew,
    };
    row(&kept);
}
