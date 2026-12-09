//! The six calls X4 makes through the kept C part's stubs: each passes on to X4's function (or a test's), counts,
//! rows a generator's result, and in 'canonical' puts the map or list in ID order before or after X4 uses it.
use core::ffi::CStr;
use core::sync::atomic::Ordering;

use x4::{Address, CText};

use super::c_api::{current, current_set, native_call};
use super::maps_apply::apply_canonical_map;
use super::rows_write::write_out_row;
use super::state::STATE;
use super::types::{Args, Mode, call};
use super::vectors_apply::{apply_canonical_candidates, apply_canonical_wares};

/// A failure: the stage names it and the next gate tick stops the session.
pub fn fail(why: &'static CStr) {
    STATE.stage.set(CText::of(why));
    STATE.failures.fetch_add(1, Ordering::SeqCst);
}

/// The module puts things in ID order now.
fn is_canonical() -> bool {
    STATE.mode.get() == Mode::CANONICAL
}

/// The ware list's sort: X4's first, then the list in ware ID order.
pub fn apply_wares(args: &Args) -> u64 {
    let result = native_call(call::WARES, args);
    STATE.calls.bump_at(call::WARES);
    if is_canonical() {
        apply_canonical_wares(args[0]);
    }
    result
}

/// A generator (container, result map, ...): X4's with the container noted for this thread's rest loops, then the
/// row and the result map in ID order.
pub fn apply_generator(site: usize, args: &Args) -> u64 {
    let saved = current();
    current_set(args[0]);
    let result = native_call(site, args);
    current_set(saved);
    STATE.calls.bump_at(site);
    write_out_row(site, args[0], args[1]);
    if is_canonical() {
        apply_canonical_map(args[1], false);
    }
    result
}

/// The existing-users walk (result, existing users, ...): the users' map in ID order (a second macro breaks a
/// tie), then X4's walk.
pub fn apply_existing(args: &Args) -> u64 {
    STATE.calls.bump_at(call::EXISTING);
    if is_canonical() {
        apply_canonical_map(args[1], true);
    }
    native_call(call::EXISTING, args)
}

/// The candidate pick (candidates, ...): the candidates in ID order, then X4's pick.
pub fn apply_pick(args: &Args) -> u64 {
    STATE.calls.bump_at(call::PICK);
    if is_canonical() {
        apply_canonical_candidates(args[0]);
    }
    native_call(call::PICK, args)
}

/// The container a generator on this thread works for (NULL outside one).
pub fn current_container() -> Address {
    current()
}
