//! The policy: pure, the tests call it (C's chome_pick, chome_role, chome_owner, chome_core_pick).
use super::types::{Cache, Core, HOLD_MS, PROCESSORS, SLOWER_LOOKS, SLOWER_PCT};

/// The home among the L3 caches: its index or -1, and the next largest cache's bytes (None with fewer than
/// two caches: C leaves `next` as it was).
pub fn pick(caches: &[Cache], any: bool) -> (i32, Option<u32>) {
    if caches.len() < 2 {
        return (-1, None);
    }
    let mut best = 0;
    for (i, cache) in caches.iter().enumerate().skip(1) {
        if cache.bytes > caches[best].bytes {
            best = i;
        }
    }
    let mut second = 0u32;
    for (i, cache) in caches.iter().enumerate() {
        if i != best && cache.bytes > second {
            second = cache.bytes;
        }
    }
    let large = u64::from(caches[best].bytes) * 2 >= u64::from(second) * 3;
    (if any || large { best as i32 } else { -1 }, Some(second))
}

/// What the process `me` gets among the n live X4 of the list, with the large cache's owner: 0 the large
/// cache, 1 the others, -1 every processor.
pub fn role(n: u32, owner: i32, me: i32) -> i32 {
    if n <= 1 || owner == me {
        0
    } else if n == 2 {
        1
    } else {
        -1
    }
}

/// The large cache's owner after a look: a dead one's place goes to the lowest process ID; an X4 slower for
/// long enough takes it over. `looks`: how often in a row this X4 has been the slower one.
pub fn owner(pids: &[i32], busy: &[i32], owner: i32, me: i32, held_ms: u32, looks: &mut u32) -> i32 {
    let (mut lowest, mut owner_busy, mut my_busy) = (me, 0i32, 0i32);
    let mut alive = false;
    for (&pid, &step) in pids.iter().zip(busy) {
        if pid < lowest {
            lowest = pid;
        }
        if pid == owner {
            alive = true;
            owner_busy = step;
        }
        if pid == me {
            my_busy = step;
        }
    }
    if !alive {
        *looks = 0;
        return lowest;
    }
    if owner == me || owner_busy == 0 || i64::from(my_busy) * 100 <= i64::from(owner_busy) * SLOWER_PCT {
        *looks = 0;
        return owner;
    }
    *looks = looks.wrapping_add(1);
    if *looks < SLOWER_LOOKS || held_ms < HOLD_MS {
        return owner;
    }
    *looks = 0;
    me
}

/// The simulation thread's core for the place-th X4: the fastest cores inside base, not processor 0's, from
/// the third on (Windows puts interrupts and what it starts on the first). 0: none.
pub fn core_pick(cores: &[Core], base: u64, place: u32) -> u64 {
    let mut top = 0u32;
    for core in cores {
        if core.mask & !base == 0 && core.speed > top {
            top = core.speed;
        }
    }
    let mut found = [0u64; PROCESSORS];
    let mut count = 0usize;
    for core in cores {
        if core.mask & !base == 0 && core.speed == top && core.mask & 1 == 0 {
            found[count] = core.mask;
            count += 1;
        }
    }
    if count < 4 { 0 } else { found[(2 + place as usize) % count] }
}
