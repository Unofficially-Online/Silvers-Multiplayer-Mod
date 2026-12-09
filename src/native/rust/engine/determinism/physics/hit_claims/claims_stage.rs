//! Admission: each claim is staged for its apply tick; a resolved projectile is consumed.
use super::state::STATE;
use super::types::{CONSUMED_CAP, Claim, INCOMING, RING, SLOTS, STAGED_MAX, Staged, Verdict, WINDOW_TICKS};

/// Admission at tick `r` (sealed at r-1-lookahead): stage each claim for its apply tick; answers how many were
/// staged (the rest count as late, far or overflow).
pub fn stage(slot: u32, claims: &[Claim], r: u64, delay: u32, lookahead: u32) -> u32 {
    let mut staged = 0;
    if slot == 0
        || slot > SLOTS
        || r < 2 + u64::from(lookahead)
        || delay == 0
        || delay as usize >= RING / 2
        || lookahead as usize >= RING / 2
    {
        return 0;
    }
    let sealed = r - 1 - u64::from(lookahead);
    for (i, claim) in claims.iter().enumerate() {
        let back = u64::from((sealed as u16).wrapping_sub(claim.observe16));
        if back > WINDOW_TICKS || back > sealed {
            STATE.counts.bump_at(Verdict::REFUSED_FAR.0 as usize);
            continue;
        }
        let observe = sealed - back;
        let apply = if claim.kind == INCOMING { r } else { observe + u64::from(delay) };
        if apply < r {
            STATE.counts.bump_at(Verdict::REFUSED_LATE.0 as usize);
            continue;
        }
        let Some(place) = place_for(apply) else {
            continue;
        };
        STATE.stage_ring.set_at2(
            place.0,
            place.1,
            Staged { claim: *claim, observe, apply, slot, index: i as u32 },
        );
        staged += 1;
    }
    staged
}

/// The next free place of the ring row for tick `apply` (the row is cleared when it held another tick), as
/// (row, place) of the ring; None when the row is full (counted as overflow).
pub fn place_for(apply: u64) -> Option<(usize, usize)> {
    let at = (apply % RING as u64) as usize;
    if STATE.stage_tick.at(at) != apply {
        STATE.stage_tick.set_at(at, apply);
        STATE.stage_count.set_at(at, 0);
    }
    let used = STATE.stage_count.at(at) as usize;
    if used >= STAGED_MAX {
        STATE.stage_overflow.bump();
        return None;
    }
    STATE.stage_count.set_at(at, used as u32 + 1);
    Some((at, used))
}

/// Whether a projectile key was consumed already.
pub fn was_consumed(key: u64) -> bool {
    for i in 0..STATE.consumed_count.get() as usize {
        if STATE.consumed.at(i) == key {
            return true;
        }
    }
    false
}

/// Remember a consumed projectile key; the oldest half is dropped when full. An applied claim also ends the
/// native projectile, so the set only has to cover the same tick and the native removal lag.
pub fn consume(key: u64) {
    if STATE.consumed_count.get() as usize >= CONSUMED_CAP {
        let half = CONSUMED_CAP / 2;
        for i in 0..half {
            STATE.consumed.set_at(i, STATE.consumed.at(half + i));
        }
        STATE.consumed_count.set(half as u32);
    }
    let n = STATE.consumed_count.get() as usize;
    STATE.consumed.set_at(n, key);
    STATE.consumed_count.set(n as u32 + 1);
}
