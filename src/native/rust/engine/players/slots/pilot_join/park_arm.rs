//! gate.pilot_join_park_at(T): the bodies' park at the join save, armed on every client that applies SAVE_AT.
use super::c_api;

/// Arm the park at `tick` (ahead of this tick); one park pending at a time: 1 armed (or already armed for the same
/// tick), 0 refused (pjoin_park_arm).
pub fn arm(tick: u64) -> i32 {
    if c_api::pilot_armed() == 0 || tick <= c_api::issued() {
        return 0;
    }
    if c_api::park_tick() != 0 && c_api::park_tick() >= c_api::issued() {
        return i32::from(c_api::park_tick() == tick);
    }
    c_api::set_park_tick(tick);
    1
}
