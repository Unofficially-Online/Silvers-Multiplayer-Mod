//! The guard and the walls (C's foot_predict/guard.h): every float operation in C's order and width.
use x4::Address;
use x4::float::to_u32_c;
use x4::math::{ceil, fabs, sqrt};

use super::c_api;
use super::model_compute::{desired, quiet_ticks, respond, same_motion, speed};
use super::poses_compute::{axes, dot};
use super::records_decode::input_at;
use super::state::STATE;
use super::types::{
    GUARD_TICKS, PUSHED_K, PUSHED_M, SEAT_S, SEEN, STUCK, STUCK_ACC, STUCK_TICKS, Slot, WALL_FRESH_S,
    WALL_REACH, WALLS,
};

/// The walk keys against what the player did this step: stuck (a wall) or pushed (X4 moving the player) hold the
/// model's place back for GUARD_TICKS.
pub fn guard_step(p: &mut Slot, n: u64) {
    if p.guard != 0 {
        p.guard -= 1;
    }
    if p.have_v == 0 {
        return;
    }
    let mut vh = [0.0; 3];
    for i in 0..3 {
        vh[i] = p.v[i] - dot(&p.v, &p.up) * p.up[i];
    }
    let speed_now = sqrt(dot(&vh, &vh));
    let mut seen = 0.0;
    let mut j = 1u32;
    while j <= quiet_ticks() && (j as usize) < SEEN && (j as u64) < n {
        let k = ((n - j as u64) % SEEN as u64) as usize;
        if p.seen_at[k] == n - j as u64 && p.seen[k] > seen {
            seen = p.seen[k];
        }
        j += 1;
    }
    let at = (n % SEEN as u64) as usize;
    p.seen_at[at] = n;
    p.seen[at] = speed_now;
    let lag = p.lag as u64;
    let Some(input) = (if n > lag { input_at(p, n - lag).copied() } else { None }) else { return };
    let mut expect = 0.0;
    let mut most = seen;
    let mut held = true;
    let mut j = 0u32;
    while j < quiet_ticks() {
        let q = if n > lag + j as u64 { input_at(p, n - lag - j as u64) } else { None };
        let Some(q) = q else {
            held = false;
            break;
        };
        let mut e = 0.0;
        if q.fwd != 0.0 {
            e += fabs(q.fwd) * speed(p, 0, q);
        }
        if q.strafe != 0.0 {
            e += fabs(q.strafe) * speed(p, 1, q);
        }
        if j == 0 {
            expect = e;
        }
        if e > most {
            most = e;
        }
        if j < STUCK_TICKS && !same_motion(q, &input) {
            held = false;
        }
        j += 1;
    }
    // Stuck: along the way the keys ask for, less than STUCK of its speed and no gain on it.
    let mut stuck = false;
    let mut h = [0.0; 3];
    let mut rt = [0.0; 3];
    if held && expect > 0.5 && p.have_v_prev != 0 && axes(&p.pose, &p.up, &mut h, &mut rt) {
        let target = desired(p, &input, &h, &rt);
        let want = sqrt(dot(&target, &target));
        if want > 0.5 {
            let mut along = 0.0;
            let mut gain = 0.0;
            for i in 0..3 {
                along += vh[i] * target[i] / want;
                gain += (p.v[i] - p.v_prev[i]) * target[i] / want;
            }
            stuck = along < STUCK * want && gain < STUCK_ACC * c_api::tick_dt();
        }
    }
    let pushed = speed_now > PUSHED_K * most + PUSHED_M;
    if pushed {
        p.seen[at] = seen; // carried on: measured against the speed before it
    }
    if stuck {
        if p.stuck == 0 {
            STATE.guards.bump_at(1);
        }
        p.guard_at = n;
    }
    p.stuck = stuck as i32;
    if pushed {
        if p.guard == 0 {
            STATE.guards.bump_at(2);
        }
        p.guard = GUARD_TICKS;
        p.guard_at = n;
    }
}

/// The ticks the simulation's own place is drawn after the walk begins.
pub fn seat_ticks() -> u32 {
    to_u32_c(ceil(SEAT_S / c_api::tick_dt()))
}

/// The side distance (squared) of a point from a wall's point, and its distance along the wall's normal.
fn wall_offsets(wall_p: &[f64; 3], wall_n: &[f64; 3], t: &[f64; 3]) -> (f64, f64) {
    let mut d = [0.0; 3];
    let mut s = 0.0;
    let mut side = 0.0;
    for k in 0..3 {
        d[k] = t[k] - wall_p[k];
        s += d[k] * wall_n[k];
    }
    for k in 0..3 {
        let q = d[k] - s * wall_n[k];
        side += q * q;
    }
    (s, side)
}

/// This step's velocity against what the keys of its update ask of the one before (X4's rule): less, with no way
/// on along the missing part, is a wall.
pub fn wall_step(p: &mut Slot, n: u64) {
    let lag = p.lag as u64;
    let input = if n > lag { input_at(p, n - lag).copied() } else { None };
    // walls the walker has passed
    for i in 0..WALLS {
        if !p.walls[i].room.is_null() && (n - p.walls[i].at) as f64 * c_api::tick_dt() > 120.0 {
            p.walls[i].room = Address::NULL; // two minutes: forgotten
        }
        if p.walls[i].room != p.room || p.room.is_null() {
            continue;
        }
        let (s, side) = wall_offsets(&p.walls[i].p, &p.walls[i].n, &p.pose.t);
        if s > 0.2 && side < WALL_REACH * WALL_REACH {
            p.walls[i].room = Address::NULL;
        }
    }
    let mut h = [0.0; 3];
    let mut rt = [0.0; 3];
    let usable = match input {
        Some(_) if p.have_v != 0 && p.have_v_prev != 0 && p.guard == 0 => {
            axes(&p.pose, &p.up, &mut h, &mut rt)
        }
        _ => false,
    };
    let Some(input) = input.filter(|_| usable) else {
        p.have_want = 0;
        return;
    };
    let target = desired(p, &input, &h, &rt);
    let mut vh = [0.0; 3];
    let mut want = [0.0; 3];
    for i in 0..3 {
        vh[i] = p.v[i] - dot(&p.v, &p.up) * p.up[i];
        want[i] = if p.have_want != 0 { p.want[i] } else { p.v_prev[i] - dot(&p.v_prev, &p.up) * p.up[i] };
    }
    respond(&target, &mut want);
    let mut e = [0.0; 3];
    for i in 0..3 {
        e[i] = want[i] - vh[i];
    }
    let miss = sqrt(dot(&e, &e));
    let asked = sqrt(dot(&want, &want));
    let speed_now = sqrt(dot(&vh, &vh));
    p.want = vh;
    p.have_want = 1; // unless a wall holds it: X4's smoothed velocity goes on behind one
    if asked < 0.3 || miss < 0.15 * asked + 0.15 || dot(&e, &target) <= 0.0 {
        return;
    }
    if speed_now > 0.1 && fabs(dot(&e, &vh)) > 0.7 * miss * speed_now && sqrt(dot(&p.v, &p.v)) > 0.85 * asked
    {
        return; // a slope or stairs take it: slower over the floor
    }
    for x in e.iter_mut() {
        *x /= miss;
    }
    if p.stuck == 0 && dot(&vh, &e) > 0.25 * dot(&target, &e) {
        return; // it still gets on that way: slower, no wall
    }
    p.want = want;
    STATE.walls_met.bump();
    p.wall_at = n;
    p.guard_at = n; // its errors are not the walk's
    let at = wall_slot(p, &e);
    p.walls[at].room = p.room;
    p.walls[at].at = n;
    p.walls[at].p = p.pose.t;
    p.walls[at].n = e;
}

/// The wall record a new wall goes to: the same wall, else a free one, else the oldest.
fn wall_slot(p: &Slot, e: &[f64; 3]) -> usize {
    let mut at = 0usize;
    for i in 0..WALLS {
        if p.walls[i].room == p.room {
            let (off, side) = wall_offsets(&p.walls[i].p, &p.walls[i].n, &p.pose.t);
            if dot(&p.walls[i].n, e) > 0.9 && fabs(off) < 0.3 && side < WALL_REACH * WALL_REACH {
                at = i;
                break; // the same one
            }
        }
        if p.walls[at].room.is_null() {
            continue;
        }
        if p.walls[i].room.is_null() || p.walls[i].at < p.walls[at].at {
            at = i;
        }
    }
    at
}

/// A place of the path held at the room's walls.
pub fn wall_clip(p: &Slot, n: u64, t: &mut [f64; 3]) {
    let mut held = false;
    for i in 0..WALLS {
        if p.walls[i].room != p.room || p.room.is_null() {
            continue;
        }
        let mut d = [0.0; 3];
        let mut s = 0.0;
        let mut side = 0.0;
        for k in 0..3 {
            d[k] = t[k] - p.walls[i].p[k];
            s += d[k] * p.walls[i].n[k];
        }
        if s <= 0.0 {
            continue;
        }
        for k in 0..3 {
            let q = d[k] - s * p.walls[i].n[k];
            side += q * q;
        }
        if (n - p.walls[i].at) as f64 * c_api::tick_dt() > WALL_FRESH_S && side > WALL_REACH * WALL_REACH {
            continue;
        }
        for k in 0..3 {
            t[k] -= s * p.walls[i].n[k];
        }
        held = true;
    }
    if held && p.slope != 0 {
        // as far up or down the floor as it gets along it
        let mut d = [0.0; 3];
        for k in 0..3 {
            d[k] = t[k] - p.pose.t[k];
        }
        let up = dot(&d, &p.up);
        for k in 0..3 {
            d[k] -= up * p.up[k];
        }
        let rise = dot(&d, &p.grad);
        for k in 0..3 {
            t[k] += (rise - up) * p.up[k];
        }
    }
}

/// Aboard something that is no station, build storage or L or XL ship (by the camera's chain above the room).
pub fn small_place() -> bool {
    let mut own = false;
    let mut i = 3u32;
    while (i as u64) < c_api::cam_count() && i < c_api::CHAIN_MAX && !c_api::image().is_null() {
        let key = c_api::cam_entry_key(i);
        let mut vt = 0u64;
        let image = c_api::image().value() as u64;
        if key.is_null()
            || c_api::sample_read_u64(key, &mut vt) == 0
            || vt < image
            || vt >= x4::image::address(x4::data::image::rva::END).value() as u64
        {
            i += 1;
            continue;
        }
        if c_api::reach_of(x4::image::rva900_of(Address::new(vt as usize)) as u32) > 0.0 {
            return false;
        }
        own = true;
        i += 1;
    }
    own
}
