//! Are the passes that read patched sites idle (C's rc_passes_idle): no region pass (region group) and no mass
//! traffic pass (traffic group) running; SetParent's context call runs in both passes, so its group asks both.
//! Fields run on the simulation thread and need no check. No task yet, or its last pass done: idle (the next kick
//! comes from the MoveWorker's frame end).
use super::c_api::{armed_groups, region_pass_idle, region_task, traffic_ready, traffic_task};
use super::types::group;

/// 1 when no armed group's pass can be reading a patched site now.
pub fn passes_idle() -> bool {
    let armed = armed_groups();
    let context = armed & (1 << group::CONTEXT) != 0;
    if context || armed & (1 << group::REGION) != 0 {
        let task = region_task();
        if !task.is_null() && region_pass_idle(task) == 0 {
            return false;
        }
    }
    if context || armed & (1 << group::TRAFFIC) != 0 {
        let task = traffic_task();
        if !task.is_null() && traffic_ready(task) == 0 {
            return false;
        }
    }
    true
}
