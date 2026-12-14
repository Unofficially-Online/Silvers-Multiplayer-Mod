//! The obstacles a Steering model avoids, copied into a fixture's sample before (phase 0) and after (phase 1)
//! the update: the list's time, its first obstacles, a longer list counted (C's flight_read_avoidance).
use x4::data::steering_flight_control_model as steering;
use x4::{Address, Ordering};

use super::state::STATE;
use super::types::{OBSTACLES, OBSTACLES_MAX, Sample};

/// X4's obstacle record's bytes.
const OBSTACLE_SIZE: usize = steering::proposed::OBSTACLE_SIZE as usize;

/// The list's begin and length when its words are readable and whole: begin <= end <= capacity, whole
/// records, at most OBSTACLES_MAX of them.
fn list(model: Address) -> Option<(Address, usize)> {
    let begin = model.offset(steering::OBSTACLES).read::<usize>()?;
    let end = model.offset(steering::OBSTACLES_END).read::<usize>()?;
    let capacity = model.offset(steering::OBSTACLES_CAPACITY).read::<usize>()?;
    if end < begin || capacity < end {
        return None;
    }
    let bytes = end - begin;
    if bytes % OBSTACLE_SIZE != 0 || bytes / OBSTACLE_SIZE > OBSTACLES_MAX {
        return None;
    }
    Some((Address::new(begin), bytes / OBSTACLE_SIZE))
}

/// Phase `phase` (0 before, 1 after) of the obstacles of `model` into `s` (a longer list: the first kept,
/// the rest counted); false when a read failed or the list is not whole.
pub fn read_avoidance(s: &Sample, model: Address, phase: u32) -> bool {
    if phase > 1 {
        return false;
    }
    let p = phase as usize;
    let Some(time) = model.offset(steering::OBSTACLES_TIME).read::<u64>() else {
        return false;
    };
    let mut times = s.avoidance_time.get();
    times[p] = time;
    s.avoidance_time.set(times);
    let Some((begin, mut count)) = list(model) else {
        return false;
    };
    if count > OBSTACLES {
        count = OBSTACLES;
        STATE.avoidance_truncated.fetch_add(1, Ordering::SeqCst);
    }
    let mut counts = s.avoidance_count.get();
    counts[p] = count as u32;
    s.avoidance_count.set(counts);
    count == 0 || s.avoidance.with_mut(|phases| begin.read_slice(phases[p][..count].as_flattened_mut()))
}
