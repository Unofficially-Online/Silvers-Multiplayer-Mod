//! The fixed-length battle manifest, import capture and enrolment by runtime ID.
use x4::{Address, os};

use super::c_api as c;
use super::types::ACTORS;
use super::x4_needs;

/// Each ID has sixteen lowercase hex digits, with exactly one comma between successive IDs.
pub const BYTES: usize = ACTORS * 17 - 1;

/// Decode all IDs and reject zeros and duplicates before consulting any gate state.
fn decode(text: &[u8]) -> Option<[u64; ACTORS]> {
    if text.len() != BYTES {
        return None;
    }
    let mut ids = [0; ACTORS];
    for (i, field) in text.chunks(17).enumerate() {
        let mut id = 0u64;
        for &byte in &field[..16] {
            let digit = match byte {
                b'0'..=b'9' => byte - b'0',
                b'a'..=b'f' => byte - b'a' + 10,
                _ => return None,
            };
            id = (id << 4) | u64::from(digit);
        }
        if id == 0 || (i + 1 < ACTORS && field[16] != b',') || ids[..i].contains(&id) {
            return None;
        }
        ids[i] = id;
    }
    Some(ids)
}

/// An exact retry after a UI reload succeeds without another boot or identity check.
pub fn arm(text: &[u8]) -> bool {
    let Some(ids) = decode(text) else {
        return false;
    };
    if c::configured.get() != 0 {
        return ids.iter().enumerate().all(|(i, &id)| c::saved(i) == id);
    }
    if c::active() == 0
        || c::boot_mode() == 0
        || c::phase() != 0
        || c::issued() != 0
        || os::thread_id() != c::ui_thread()
        || c::identity_installed() == 0
        || c::path_installed() == 0
        || c::path_options() & 1 == 0
    {
        return false;
    }
    for (i, id) in ids.into_iter().enumerate() {
        c::set_saved(i, id);
    }
    c::configured.set(1);
    true
}

/// Save import supplies the first object and runtime pair under the fixture's own lock.
pub fn capture(object: Address, runtime: u64, saved: u64) {
    if c::configured.get() == 0 {
        return;
    }
    let Some(i) = (0..ACTORS).find(|&i| c::saved(i) == saved) else {
        return;
    };
    c::lock.with_exclusive(|| {
        if c::imports_for(i) != 0 || object.is_null() || runtime == 0 || c::bound.get() != 0 {
            c::failure();
        } else {
            c::set_object(i, object);
            c::set_runtime(i, runtime);
            c::set_imports(i, 1);
        }
    });
}

/// Advance the count only for an actor's first successful enrolment.
pub fn mark(i: usize) {
    if c::is_enrolled(i) == 0 {
        c::set_enrolled(i);
        c::enrolled.set(c::enrolled.get().wrapping_add(1));
    }
}

/// Match the caller's runtime, the registered actor and the live identity before enrolling.
pub fn enroll(actor: u32, runtime: u64) -> bool {
    if !(1..=ACTORS as u32).contains(&actor)
        || c::bound.get() != ACTORS as u32
        || c::prepared.get() != ACTORS as u32
        || c::failures.get() != 0
    {
        return false;
    }
    let i = actor as usize - 1;
    if runtime != c::runtime(i)
        || c::component(i) != c::object(i)
        || c::registered_id(i) != runtime
        || x4_needs::runtime(c::object(i)) != Some(runtime)
        || c::lookup(runtime) != c::saved(i)
    {
        return false;
    }
    mark(i);
    true
}
