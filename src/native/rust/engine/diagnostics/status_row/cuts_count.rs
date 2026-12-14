//! A row's cut, counted under its method's name (srow_count).
use x4::{CText, Ordering};

use super::state::STATE;
use super::types::{NAME, NAMES};

/// C's `!strncmp(kept, name, NAME - 1)`: the first NAME - 1 characters equal, up to a 0.
fn same_name(kept: &[core::ffi::c_char; NAME], name: &[u8]) -> bool {
    for (k, &c) in kept.iter().enumerate().take(NAME - 1) {
        let a = c as u8;
        let b = name.get(k).copied().unwrap_or(0);
        if a != b {
            return false;
        }
        if a == 0 {
            return true;
        }
    }
    true
}

/// One more cut of method `name`: its own count, or the unnamed one past NAMES methods (srow_count).
pub fn count(name: CText) {
    // C reads the name only here (strncmp, snprintf): a NULL name faults as C's
    let name = name.bytes().expect("srow_done name");
    STATE.cuts.fetch_add(1, Ordering::SeqCst);
    let named = STATE.name_count.get() as usize;
    for i in 0..named {
        if same_name(&STATE.names.at(i), name) {
            STATE.name_cuts.bump_at(i);
            return;
        }
    }
    if named == NAMES {
        STATE.unnamed.bump();
        return;
    }
    // C: snprintf(srow_names[n], SROW_NAME, "%s", name)
    let mut kept = [0; NAME];
    for (to, &from) in kept.iter_mut().zip(name.iter().take(NAME - 1)) {
        *to = from as core::ffi::c_char;
    }
    STATE.names.set_at(named, kept);
    STATE.name_cuts.set_at(named, 1);
    STATE.name_count.set(named as u32 + 1);
}
