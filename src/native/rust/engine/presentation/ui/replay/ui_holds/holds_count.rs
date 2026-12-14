//! The holds X4 took natively before the arming (or while off), counted per component under a spin lock, so a
//! release gives back natively only what X4 took natively.
use x4::{Component, Ordering};

use super::state::STATE;
use super::types::{FREE, Held, NATIVE};

/// Takes the spin lock (uih_enter).
fn enter() {
    while STATE.lock.compare_exchange(0, 1, Ordering::SeqCst, Ordering::SeqCst).is_err() {
        core::hint::spin_loop();
    }
}

/// Gives the spin lock back (uih_leave).
fn leave() {
    STATE.lock.swap(0, Ordering::SeqCst);
}

/// A hold X4 took natively for this component is given back natively: true when there was one
/// (uih_take_native).
pub fn count_given_back(component: Option<Component>) -> bool {
    let mut found = false;
    enter();
    for i in 0..NATIVE {
        let held = STATE.held.at(i);
        if held.component == component && held.count != 0 {
            let count = held.count - 1;
            let component = if count == 0 { None } else { held.component };
            STATE.held.set_at(i, Held { component, count });
            found = true;
            break;
        }
    }
    leave();
    found
}

/// Remembers `count` holds X4 took natively, so that they are given back natively (uih_note_native).
pub fn count_taken(component: Option<Component>, count: u32) {
    if component.is_none() || count == 0 {
        return;
    }
    enter();
    let mut free_at = NATIVE;
    for i in 0..NATIVE {
        let held = STATE.held.at(i);
        if held.component == component {
            STATE.held.set_at(i, Held { component, count: held.count.wrapping_add(count) });
            free_at = NATIVE + 1;
            break;
        }
        if held.component.is_none() && free_at == NATIVE {
            free_at = i;
        }
    }
    if free_at < NATIVE {
        STATE.held.set_at(free_at, Held { component, count });
    }
    leave();
}

/// Every entry free (C's memset of uih_held at the arming).
pub fn count_cleared() {
    STATE.held.fill(FREE);
}
