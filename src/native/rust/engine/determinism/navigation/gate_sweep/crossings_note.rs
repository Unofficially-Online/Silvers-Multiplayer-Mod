//! After X4's update of a gate: every view point's ship measured in the gate's frame; a crossing of the trigger's
//! slab inside its disc that no step touched is noted, for its hand-over GSW_DELAY ticks later.
use x4::data::{class_id, component};
use x4::{Address, Ordering};

use super::c_api;
use super::entries_find::find;
use super::lock_take::locked;
use super::state::STATE;
use super::types::{GAP, NEAR};

/// The matrix GetTransformRelativeTo starts from (C's m[16] initializer).
const START_MATRIX: [f32; 16] =
    [0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0];

/// The side of the slab `z` is on: +1 above, -1 below, 0 inside.
fn side_of(z: f32, half: f32) -> i32 {
    if z > half {
        1
    } else if z < -half {
        -1
    } else {
        0
    }
}

/// A gate and one of the players' ships, as the sweep measured them.
struct Pair {
    /// The gate.
    gate: Address,
    /// Its runtime ID.
    gate_id: u64,
    /// The ship.
    ship: Address,
    /// Its runtime ID.
    ship_id: u64,
}

/// The ship at (x, y, z) in the gate's frame, under the lock: its pair's last point, and a crossing when it changed
/// sides inside the disc of `radius` and `half` thickness.
fn note(pair: &Pair, tick: u64, at: [f32; 3], radius: f32, half: f32) {
    let [x, y, z] = at;
    let cur = side_of(z, half);
    locked(|| {
        STATE.entries.with_mut(|entries| {
            let Some(k) = find(entries, pair.gate_id, pair.ship_id, tick, true) else {
                return;
            };
            let e = &mut entries[k];
            if e.tick == 0 || tick <= e.tick || tick - e.tick > GAP {
                e.side = 0;
                e.touched = 0;
            }
            if cur != 0 {
                if e.side != 0 && cur != i32::from(e.side) && e.pending == 0 {
                    let t = e.z / (e.z - z);
                    let cx = e.x + t * (x - e.x);
                    let cy = e.y + t * (y - e.y);
                    if cx * cx + cy * cy <= radius * radius {
                        e.pending = 1;
                        e.taken = e.touched;
                        e.noted = tick;
                        e.gate = pair.gate;
                        e.ship = pair.ship;
                        STATE.crossings.fetch_add(1, Ordering::SeqCst);
                        if e.taken != 0 {
                            STATE.taken.fetch_add(1, Ordering::SeqCst);
                        }
                    }
                }
                e.side = cur as i8;
                e.x = x;
                e.y = y;
                e.z = z;
                e.touched = 0;
            }
            e.tick = tick;
        });
    });
}

/// The sweep after X4's update of `gate` (C's gsw_sweep).
pub fn sweep(gate: Address) {
    if gate.is_null() {
        return;
    }
    let Some((radius, half)) = c_api::disc(gate) else {
        return;
    };
    let Some(gate_id) = gate.offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return;
    };
    if c_api::view_players_active() == 0 {
        return;
    }
    let Some(now) = c_api::now() else {
        return;
    };
    let tick = c_api::tick();
    let count = c_api::view_point_count();
    STATE.updates.fetch_add(1, Ordering::SeqCst);
    for i in 0..count {
        let ship = c_api::view_ship(i);
        if ship.is_null() {
            continue;
        }
        let Some(ship_id) = ship.offset(component::RUNTIME_ID.offset).read::<u64>() else {
            continue;
        };
        if ship_id != c_api::view_id(i) || !c_api::is_class(ship, class_id::proposed::OBJECT) {
            continue;
        }
        let mut m = START_MATRIX;
        c_api::transform(ship, &mut m, now.load_plain::<f64>(), gate);
        let (x, y, z) = (m[0], m[1], m[2]);
        if !(x.abs() < NEAR && y.abs() < NEAR && z.abs() < NEAR) {
            continue;
        }
        note(&Pair { gate, gate_id, ship, ship_id }, tick, [x, y, z], radius, half);
    }
}
