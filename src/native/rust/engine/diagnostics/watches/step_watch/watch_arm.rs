//! The watch's thread (started by the kept C arming): a poll every PERIOD_MS until its stop event; and the
//! tests' stop (poll.h's swatch_main and swatch_stop).
use x4::CText;
use x4::thread::{WAIT_SIGNALLED, WAIT_TIMED_OUT};

use super::c_api;
use super::state::STATE;
use super::stretches_compute;
use super::types::PERIOD_MS;

/// The watch thread's body: the module table, then one poll per period until the stop event (swatch_main).
/// No state is borrowed across the wait.
pub fn run() -> u32 {
    c_api::modules_take();
    loop {
        // C waits on the event as it is now; a NULL event fails the wait, which ends the loop as here
        let Some(stop) = STATE.arming.stop_event.get() else {
            break;
        };
        if stop.wait(PERIOD_MS) != WAIT_TIMED_OUT {
            break;
        }
        stretches_compute::poll();
    }
    0
}

/// Tests only: the thread ends after its current poll; the watched threads' handles are closed (swatch_stop).
pub fn stop() {
    let arming = &STATE.arming;
    let Some(handle) = arming.handle.get() else {
        return;
    };
    if let Some(event) = arming.stop_event.get() {
        event.set();
    }
    if handle.wait(5000) == WAIT_SIGNALLED {
        handle.close();
        if let Some(event) = arming.stop_event.get() {
            event.close();
        }
        arming.handle.set(None);
        arming.stop_event.set(None);
        arming.armed.set(0);
        arming.stage.set(CText::of(c"stopped"));
    } else {
        arming.stage.set(CText::of(c"stop_timeout"));
    }
    for watched in &STATE.threads {
        if let Some(open) = watched.handle.get() {
            open.close();
        }
        watched.id.set(0);
        watched.handle.set(None);
        watched.teb.set(x4::Address::NULL);
    }
}
