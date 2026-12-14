//! Only the grant and the stop share a lock. Resampling the game must happen between lock acquisitions.
use x4::CText;

use super::c_api::{self as c, Frame};
use super::types::{FRAME_BYTES, GO, Hold, STOP, STOP_FAILURE, STOP_NORMAL, TICK_LIMIT};

/// Do not attribute an unlocked read failure to the fixture once a stop has won.
pub fn fail(stage: CText) {
    c::lock();
    let failed = c::active() != 0 && c::finishing.get() == 0;
    if failed {
        c::stage(stage);
        c::count_failure();
    }
    c::unlock();
    if failed {
        c::finish(STOP_FAILURE);
    }
}

/// Compare the complete freshly encoded frame before comparing the local clock and bank guards.
pub fn held(tick: u32, frame: Frame) -> bool {
    if tick > c::limit() || tick > TICK_LIMIT || c::frame_count() <= tick as i32 || c::length(tick) == 0 {
        return false;
    }
    let mut bytes = [0; FRAME_BYTES];
    let mut hold = Hold::default();
    let length = frame.sample(tick, &mut bytes, &mut hold);
    length == c::length(tick) as usize
        && c::same_bytes(tick, &bytes, length) != 0
        && c::same_hold(tick, &hold) != 0
}

/// The same three gate conditions must hold on both sides of the re-read.
fn live() -> bool {
    c::active() != 0 && c::finishing.get() == 0 && c::connected() != 0
}

/// A changed local sample fails only if the epoch still belongs to this tick.
pub fn accept(tick: u32, result: i32, frame: Frame) -> i32 {
    c::lock();
    if !live() {
        c::unlock();
        return 0;
    }
    let epoch = c::epoch.get();
    c::unlock();
    let unchanged = held(tick, frame);
    c::lock();
    let accepted = if !live() || epoch != c::epoch.get() {
        0
    } else if !unchanged || !frame.current(tick) {
        -1
    } else if result == GO {
        c::save_game();
        c::issue();
        c::epoch.set(c::epoch.get().wrapping_add(1));
        c::stage(CText::of(c"permitted"));
        1
    } else {
        c::draining.set(1);
        c::set_reason(if result == STOP { STOP_NORMAL } else { STOP_FAILURE });
        c::epoch.set(c::epoch.get().wrapping_add(1));
        c::deactivate();
        1
    };
    c::unlock();
    accepted
}
