//! Arming the 'all' part before the first admitted frame, with the hook installed (attention_all_arm).
use x4::{CText, gate};

use super::state::STATE;

/// Arm on the frame thread of an active session before its first tick: both tables and the counters cleared.
/// Answers C's int: 1 armed now; once armed, the hook's installed flag; 0 refused.
pub fn arm() -> i32 {
    let objects = &STATE.objects;
    if objects.armed.is_set() {
        return STATE.entry.installed.raw();
    }
    if !STATE.entry.installed.is_set()
        || !gate::active()
        || (gate::boot_mode() != 0 && gate::boot_phase() != 0)
        || gate::tick() != 0
        || !gate::on_frame_thread()
    {
        return 0;
    }
    objects.keys.fill(0);
    objects.key_count.set(0);
    objects.unmapped_ids.fill(0);
    objects.unmapped_id_count.set(0);
    objects.calls.set(0);
    objects.inits.set(0);
    objects.unmapped_calls.set(0);
    objects.first_tick.set(0);
    objects.frame_calls.set(0);
    objects.frame_inits.set(0);
    objects.tick.set(u64::MAX);
    objects.stage.set(CText::of(c"armed"));
    objects.armed.set(true);
    1
}
