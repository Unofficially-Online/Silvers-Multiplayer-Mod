//! The first-Move table and the tick tally (C: gdl_first_move, gdl_roll).
use super::c_api;
use super::state::{STATE, now_update};
use super::types::{TABLE, TABLE_FULL, Tally};

/// 1 when the sector's runtime ID was new (now recorded), 0 when known, -1 when the table is full.
pub fn first_move(runtime: u64) -> i32 {
    let mask = TABLE - 1;
    let mut h = (c_api::lockstep_mix(runtime) & mask as u64) as usize;
    for _ in 0..TABLE {
        let held = STATE.seen.at(h);
        if held == runtime {
            return 0;
        }
        if held == 0 {
            if STATE.seen_count.get() >= TABLE_FULL {
                return -1;
            }
            STATE.seen.set_at(h, runtime);
            STATE.seen_count.set(STATE.seen_count.get() + 1);
            return 1;
        }
        h = (h + 1) & mask;
    }
    -1
}

/// Open the tally of `tick` (the previous one kept as the last).
pub fn roll(tick: u64) {
    let now = STATE.now.get();
    if now.open != 0 && now.tick == tick {
        return;
    }
    if now.open != 0 {
        STATE.last.set(now);
    }
    STATE.now.set(Tally::ZERO);
    now_update(|now| {
        now.tick = tick;
        now.open = 1;
    });
}
