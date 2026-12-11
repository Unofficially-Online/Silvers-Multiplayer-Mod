//! gate.render_rng_split's arming (C's render_rng_arm): UI thread, before the first step.
use core::ffi::c_int;

use x4::{CText, Ordering, gate, lockstep};

use super::c_api;
use super::entry_install::swap;
use super::pins_verify::{foreign_patch, pins};
use super::renders_set::x4_move;
use super::state::STATE;
use super::types::{DOMAIN, Mode};

/// Armed in `mode` (split or observe): the private word seeded, the counters zero, our wrapper in X4's entry. A
/// rerun once installed (after a loading-UI reload) answers whether the session runs in the same mode.
pub fn arm(mode: c_int) -> bool {
    if STATE.installed.get() != 0 {
        return gate::active() && mode == STATE.mode.get().value();
    }
    let known = mode == Mode::SPLIT.value() || mode == Mode::OBSERVE.value();
    if !known
        || !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || !pins()
    {
        return false;
    }
    if foreign_patch() {
        STATE.stage.set(CText::of(c"foreign_patch"));
        return false;
    }
    STATE.word.set(lockstep::seed(DOMAIN, 0, 0, 0, 0, 0));
    STATE.mode.set(Mode::from(mode));
    STATE.calls.set(0);
    STATE.steps.set(0);
    STATE.unknown.set(0);
    STATE.ids.set(0);
    STATE.foreign.set(0);
    STATE.frame.set(u64::MAX);
    if !swap(x4_move(), c_api::move_wrapped_code()) {
        STATE.stage.set(CText::of(c"entry"));
        return false;
    }
    STATE.installed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    STATE.active.swap(1, Ordering::SeqCst);
    true
}
