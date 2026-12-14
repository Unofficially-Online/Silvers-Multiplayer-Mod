//! Several X4 on one PC: one look at the shared list (C's chome_look).
use x4::{Address, os};

use super::c_api;
use super::policy::{owner, role};
use super::processor_read::alive;
use super::sets_apply::apply;
use super::state::STATE;
use super::types::{PIDS, shared};

/// The list's LONG at `offset`.
fn slot(offset: usize) -> Address {
    STATE.list.get().offset(offset)
}

/// C's InterlockedExchange on a LONG of the list (its answer unused).
fn exchange(at: Address, value: i32) {
    // DECLARED DEVIATION: a compare-and-swap loop (x4 has no 32-bit exchange); the same atomic store.
    loop {
        let was = at.load_plain::<i32>();
        if at.compare_exchange_i32(was, value) == was {
            return;
        }
    }
}

/// This X4's step into the list, the live X4 and the large cache's owner after this look, then the
/// processors for this X4's role.
pub fn look() {
    let me = os::process_id() as i32;
    let (mut live, mut busy) = ([0i32; PIDS], [0i32; PIDS]);
    let (mut n, mut place) = (0usize, 0u32);
    let mut listed = false;
    let now_us = c_api::render_busy_mean_us() as i32;
    if now_us > 0 {
        let was = STATE.busy.get();
        STATE.busy.set(if was != 0 { (7i32.wrapping_mul(was).wrapping_add(now_us)) / 8 } else { now_us });
    }
    for i in 0..PIDS {
        let pid_at = slot(shared::PID + 4 * i);
        let pid = pid_at.load_plain::<i32>();
        if pid == 0 {
            continue;
        }
        if !alive(pid) {
            pid_at.compare_exchange_i32(pid, 0);
            continue;
        }
        let busy_at = slot(shared::BUSY + 4 * i);
        if pid == me {
            listed = true;
            exchange(busy_at, STATE.busy.get());
        }
        busy[n] = busy_at.load_plain::<i32>();
        live[n] = pid;
        n += 1;
    }
    let mut i = 0;
    while !listed && i < PIDS {
        if slot(shared::PID + 4 * i).compare_exchange_i32(0, me) == 0 {
            listed = true;
            exchange(slot(shared::BUSY + 4 * i), STATE.busy.get());
            busy[n] = STATE.busy.get();
            live[n] = me;
            n += 1;
        }
        i += 1;
    }
    STATE.x4s.set(n as u32);
    if !listed {
        return;
    }
    let owner_at = slot(shared::OWNER);
    let was = owner_at.load_plain::<i32>();
    let now = os::tick_count() as i32;
    let held = now.wrapping_sub(slot(shared::CHANGED).load_plain::<i32>()) as u32;
    let mut looks = STATE.looks.get();
    let next = owner(&live[..n], &busy[..n], was, me, held, &mut looks);
    STATE.looks.set(looks);
    if next != was && owner_at.compare_exchange_i32(was, next) == was {
        exchange(slot(shared::CHANGED), now);
    }
    for &pid in &live[..n] {
        if pid < me {
            place += 1;
        }
    }
    let role = if STATE.home.get().mask != 0 { role(n as u32, owner_at.load_plain::<i32>(), me) } else { -1 };
    // Alone on its half: the first core there.
    apply(role, if role == -1 { place } else { 0 });
}
