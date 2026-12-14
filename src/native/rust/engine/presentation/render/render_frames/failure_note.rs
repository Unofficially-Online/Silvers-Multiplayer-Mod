//! A failure's note and the X4 bytes a render-only frame relies on (C's rf_fail, rf_pins).
use x4::data::{frame, move_worker};
use x4::{CText, Ordering, require};

use super::state::STATE;

/// Notes the first failure's reason, the stage "failed" and the count; answers false (C's 0).
pub fn fail(why: CText) -> bool {
    if STATE.why.get().is(c"-") {
        STATE.why.set(why);
    }
    STATE.stage.set(CText::of(c"failed"));
    STATE.failed.set(1);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// X4.exe 9.00's FrameTick dt use, MoveWorker's slot walk and its sound step, checked once before the first frame.
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let ok = require::pin_ok(&frame::proposed::pin::TICK_DT_USE)
            && require::pin_ok(&move_worker::proposed::pin::RUN_VBI_SLOTS)
            && require::pin_ok(&move_worker::proposed::pin::RUN_SOUND_STEP_ON_LATER_TIME);
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
