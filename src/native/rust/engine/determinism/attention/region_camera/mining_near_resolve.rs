//! Mining near the view points (C's rc_mining_near, entered by the mining group's jump thunk in X4's region object
//! search): is `pos` in `frame` near a latched view point of `cluster`? The distances come from the simulation's
//! transforms at the thread's game time (determinism/attention/mining_near's dist2 and verdict); the hybrid owner's
//! own ship counts only inside its sector. And highway_speed's seed (C's rc_hw_speed_seed, entered by three jump
//! thunks): an AI ship's tube speed jitter from its world identity key. Simulation floats (the mining verdict) in
//! C's order. Region pass thread.
use x4::{Address, Ordering};

use super::c_api::{WORLD_KEY_NONE, hybrid_inside, mining_dist2, mining_is_near, pick_rows_ticks, world_key};
use super::pick_rows_log::{Extra, note};
use super::shape::thread_class_get::is_below;
use super::state::STATE;
use super::transform_get::{thread_time, transform_in};
use super::types::{STANDINS, object};

/// The policy row's site of a mining answer.
const MINING_SITE: u32 = 0x109;

/// Whether `pos` (in `frame`) is near a latched view point in `cluster` (X4's answer for its region object search).
pub fn mining_near(cluster: Address, pos: Address, frame: Address) -> bool {
    STATE.mining_calls.fetch_add(1, Ordering::SeqCst);
    let count = STATE.shape_count.load(Ordering::SeqCst);
    let mut best = -1.0f32;
    let mut candidates = 0u8;
    if !cluster.is_null() && !pos.is_null() && !frame.is_null() {
        if !is_below(frame, cluster) {
            STATE.mining_foreign.fetch_add(1, Ordering::SeqCst);
        } else {
            let now = thread_time();
            let mut frame_pose = None;
            let own = STATE.shape_own.load(Ordering::SeqCst);
            let mut i = 0;
            while i < count && i < STANDINS as i32 {
                let point = Address::new(STATE.shape_points.at(i as usize).value());
                if point.is_null()
                    || STATE.shape_clusters.at(i as usize).value() != cluster.value()
                    || (i == own && hybrid_inside(frame) == 0)
                {
                    i += 1;
                    continue; // hybrid: the owner's ship counts inside its sector only
                }
                let f = *frame_pose.get_or_insert_with(|| transform_in(frame, now, cluster));
                let v = transform_in(point, now, cluster);
                let d = mining_dist2(&f.m, &v.m, pos);
                candidates += 1;
                if best < 0.0 || d < best {
                    best = d;
                }
                i += 1;
            }
        }
    }
    let is_near = mining_is_near(best) != 0;
    if is_near {
        STATE.mining_near_count.fetch_add(1, Ordering::SeqCst);
    }
    if pick_rows_ticks() != 0 && !cluster.is_null() {
        let row = [best, f32::from(candidates), f32::from(u8::from(is_near))];
        note(MINING_SITE, cluster, object::R12, i32::from(is_near), Extra::Position(row));
    }
    is_near
}

/// The seed of an AI ship's tube speed jitter: the world identity key of `runtime` (0 unmapped or none).
pub fn speed_seed(runtime: u64) -> u64 {
    let mut class = WORLD_KEY_NONE;
    let key = if runtime != 0 { world_key(runtime, &mut class) } else { 0 };
    let counter = if key != 0 { &STATE.hw_speed_keyed } else { &STATE.hw_speed_unmapped };
    counter.fetch_add(1, Ordering::SeqCst);
    key
}
