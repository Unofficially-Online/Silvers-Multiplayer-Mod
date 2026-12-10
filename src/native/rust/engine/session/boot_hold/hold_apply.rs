//! The redirected AIDirector::Move call: skipped once during the boot, run unchanged otherwise.
use x4::c::Opaque;
use x4::data::ai_director;
use x4::{CText, Ordering, gate, image};

use super::state::STATE;
use super::types::MoveFn;
use super::wakes_count::wakes;

/// The hook X4's call reaches through thunk slot 2032 (BOOT_HOLD_THUNK): the hold over X4's own Move
/// (boot_hold_move).
pub fn move_through(director: Opaque) {
    execute(ai_director::function::MOVE.as_c_fn::<MoveFn>(), director);
}

/// One Move call: skipped while the gate boots in phase 2 with no admitted tick (the UI thread, X4's director);
/// the first call after the admission records the release; every other call runs `original` (boot_hold_execute).
pub fn execute(original: MoveFn, director: Opaque) {
    STATE.moves.bump();
    if STATE.active.load(Ordering::SeqCst) != 0
        && gate::active()
        && gate::boot_mode() != 0
        && gate::boot_phase() == 2
        && gate::tick() == 0
    {
        if gate::on_frame_thread()
            && director.value() == image::load_global(&ai_director::global::INSTANCE).value()
        {
            STATE.held.bump();
            STATE.pending.set(wakes(director));
            STATE.stage.set(CText::of(c"held"));
            return;
        }
        STATE.failures.fetch_add(1, Ordering::SeqCst);
        STATE.stage.set(CText::of(c"hold_foreign"));
    } else if STATE.admitted.get() != 0 && STATE.released.get() == 0 && gate::active() && gate::tick() != 0 {
        STATE.released.set(gate::tick());
        STATE.release_pending.set(wakes(director));
        STATE.stage.set(CText::of(c"released"));
    }
    original(director);
}
