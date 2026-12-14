//! The other players' sectors as indices into the worker's sector list (C's gplay_sector, gplay_indices).
use x4::Address;
use x4::data::{component, gravidar, std_vector};

use super::c_api::{portable_id, view_ancestor_sector, view_count, view_id, view_object};
use super::state::STATE;
use super::types::{FNV_OFFSET, FNV_PRIME, MAX, SECTOR_RECORD_BYTES, VIEW_MAX};

/// The sector of view point `point` (the tests' stand-in when set): NULL when the point's object is gone or no longer
/// the one latched (its runtime ID read guarded).
fn find_sector(point: u32) -> Address {
    if let Some(sector_test) = STATE.sector_test.get() {
        return Address::new(sector_test(point) as usize);
    }
    let object = view_object(point);
    if object.is_null() {
        return Address::NULL;
    }
    match object.offset(component::RUNTIME_ID.offset).read::<u64>() {
        Some(id) if id != 0 && id == view_id(point) => view_ancestor_sector(object),
        _ => Address::NULL,
    }
}

/// The list indices of the sectors of players 2..N into `out` (slot order, each once, player 1's own left out): how
/// many, and player 1's entry. `counts`: the pass itself (the counters and the list hash).
pub fn find_indices(worker: Address, out: &mut [u64; MAX], counts: bool) -> (usize, u64) {
    let list = worker.offset(gravidar::SECTOR_LIST);
    let begin = list.offset(std_vector::proposed::BEGIN).load_plain::<Address>();
    let end = list.offset(std_vector::proposed::END).load_plain::<Address>();
    let own = worker.offset(gravidar::PLAYER_SECTOR_INDEX).load_plain::<u64>();
    let records = if !begin.is_null() && end.value() > begin.value() {
        ((end.value() - begin.value()) / SECTOR_RECORD_BYTES) as u64
    } else {
        0
    };
    let points = if STATE.sector_test.get().is_some() { STATE.points_test.get() } else { view_count() };
    let mut n = 0usize;
    let mut hash = FNV_OFFSET;
    let mut p = 0u32;
    while p < points && p < VIEW_MAX && n < MAX {
        let sector = find_sector(p);
        p += 1;
        let mut at = 0u64;
        while !sector.is_null()
            && at < records
            && begin.offset(at as usize * SECTOR_RECORD_BYTES).load_plain::<u64>() != sector.value() as u64
        {
            at += 1;
        }
        if sector.is_null() || at >= records {
            STATE.nowhere.set(STATE.nowhere.get() + u64::from(counts));
            continue;
        }
        let listed = out[..n].contains(&at);
        if at == own || listed {
            STATE.shared.set(STATE.shared.get() + u64::from(counts));
            continue;
        }
        out[n] = at;
        n += 1;
        if counts && STATE.sector_test.get().is_none() {
            let id = sector.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(0);
            hash = (hash ^ portable_id(id)).wrapping_mul(FNV_PRIME);
        }
    }
    if counts {
        STATE.list.set(hash);
    }
    (n, own)
}
