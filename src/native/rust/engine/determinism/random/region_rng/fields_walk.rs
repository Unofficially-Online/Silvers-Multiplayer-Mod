//! A region's DamageFields: the walk of its field vector (guarded reads; at most FIELD_CAP followed, the rest
//! counted), remembered per region. Rows and status only: nothing the walk finds reaches the simulation.
use x4::data::{damage_field, region};
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{FIELD_CAP, FIELD_MAX, Field, MEMO, MEMO_SEED, Memo};

/// Forget every region's walk (C's region_rng_memo_flush).
pub fn memo_flush() {
    STATE.memo.fill(Memo::ZERO);
    super::changed_fields::arm();
}

/// The address a DamageField's first word holds (U::Regions::DamageField's vtable).
fn field_vtable() -> u64 {
    image::address(damage_field::global::VTABLE.rva).value() as u64
}

/// The DamageFields of `object`'s field vector into `out`, `count` of them; false when the vector or a field
/// is unreadable (C's region_rng_fields). `counted`: fields past the cap count into the status.
pub fn fields(object: Address, out: &mut [Field; FIELD_CAP], count: &mut u32, counted: bool) -> bool {
    walk(object, count, counted, |i, field| out[i] = field)
}

/// One guarded snapshot, either materialized in full or filtered as times arrive. A vtable mismatch
/// invalidates the memo prefix: a subsequent call with ordinal zero replaces it, or count ends at zero.
pub fn walk(object: Address, count: &mut u32, counted: bool, mut take: impl FnMut(usize, Field)) -> bool {
    *count = 0;
    let Some(bounds) = c_api::read_pair(object.offset(region::FIELDS)) else {
        return false;
    };
    if bounds[1] < bounds[0]
        || (bounds[1] - bounds[0]) & 7 != 0
        || (bounds[1] - bounds[0]) / 8 > FIELD_MAX as u64
        || (bounds[1] > bounds[0] && bounds[0] == 0)
    {
        return false;
    }
    let n = ((bounds[1] - bounds[0]) / 8) as usize;
    let mut pointers = [0u64; FIELD_MAX];
    if n != 0 && !c_api::read_vector(Address::new(bounds[0] as usize), &mut pointers, 8 * n) {
        return false;
    }
    let mut hash = c_api::lockstep_mix(MEMO_SEED ^ n as u64);
    for &pointer in &pointers[..n] {
        hash = c_api::lockstep_mix(hash ^ pointer);
    }
    let set = (c_api::lockstep_mix(object.value() as u64) & (MEMO as u64 - 2)) as usize;
    let mut way = if STATE.memo.at(set + 1).region == object.value() { set + 1 } else { set };
    let memo = STATE.memo.at(way);
    if memo.region == object.value()
        && memo.begin as u64 == bounds[0]
        && memo.n as usize == n
        && memo.hash == hash
    {
        match memo_fields(&memo, &pointers, &mut take) {
            None => return false,
            Some(true) => {
                *count = memo.found;
                if counted && memo.overflow != 0 {
                    STATE.counts.field_overflow.fetch_add(i64::from(memo.overflow), Ordering::SeqCst);
                }
                STATE.counts.memo_hits.fetch_add(1, Ordering::SeqCst);
                return true;
            }
            Some(false) => {}
        }
    }
    STATE.counts.walks.fetch_add(1, Ordering::SeqCst);
    let mut overflow = 0u32;
    let mut indices = [0u16; FIELD_CAP];
    for (i, &field) in pointers[..n].iter().enumerate() {
        let vtable = if field == 0 { None } else { c_api::read_word(Address::new(field as usize)) };
        let Some(vtable) = vtable else {
            *count = 0;
            return false;
        };
        if vtable != field_vtable() {
            continue;
        }
        if *count as usize == FIELD_CAP {
            overflow += 1;
            if counted {
                STATE.counts.field_overflow.fetch_add(1, Ordering::SeqCst);
            }
            continue;
        }
        let Some(times) = c_api::read_pair(Address::new(field as usize).offset(damage_field::LAST_PASS_TIME))
        else {
            *count = 0;
            return false;
        };
        let slot = *count as usize;
        indices[slot] = i as u16;
        take(
            slot,
            Field { field: field as usize, last: times[0], due: times[1], index: i as u32, pad: [0; 4] },
        );
        *count += 1;
    }
    if STATE.memo.at(way).region != object.value() {
        way = if STATE.memo.at(set).region == 0 {
            set
        } else if STATE.memo.at(set + 1).region == 0 {
            set + 1
        } else {
            set + ((c_api::lockstep_mix(hash) >> 32) & 1) as usize
        };
    }
    let mut kept = STATE.memo.at(way);
    kept.region = object.value();
    kept.begin = bounds[0] as usize;
    kept.n = n as u32;
    kept.hash = hash;
    kept.found = *count;
    kept.overflow = overflow;
    let found = *count as usize;
    kept.index[..found].copy_from_slice(&indices[..found]);
    STATE.memo.set_at(way, kept);
    true
}

/// The remembered fields again from `pointers`, each still a DamageField: Some(true) all were, Some(false) one
/// is another object now (walk again), None a field is unreadable.
fn memo_fields(
    memo: &Memo,
    pointers: &[u64; FIELD_MAX],
    take: &mut impl FnMut(usize, Field),
) -> Option<bool> {
    for (slot, &index) in memo.index.iter().take(memo.found as usize).enumerate() {
        let i = usize::from(index);
        if pointers[i] == 0 {
            return None;
        }
        let vtable = c_api::read_word(Address::new(pointers[i] as usize))?;
        if vtable != field_vtable() {
            return Some(false);
        }
        let times =
            c_api::read_pair(Address::new(pointers[i] as usize).offset(damage_field::LAST_PASS_TIME))?;
        take(
            slot,
            Field {
                field: pointers[i] as usize,
                last: times[0],
                due: times[1],
                index: i as u32,
                pad: [0; 4],
            },
        );
    }
    Some(true)
}
