//! Join and continue, the saver's side: the claims' hash the rows compare, and the table as one line for the join
//! package ("v2|", the claims, "|", the active missions of slots 2..N).
use x4::Row;

use super::c_api;
use super::state::STATE;
use super::types::{ACTIVE_HASH_SALT, FNV_BASIS, FNV_PRIME, SLOTS_U32};

/// C's `n + snprintf(out + n, cap - n, ...)`: one snprintf call written by `part` at byte `n` of `out`, cut at the
/// end and 0-ended as snprintf, answering n plus the full length (callers keep 0 <= n < cap).
pub fn text_write(out: &mut [u8], n: i32, part: impl FnOnce(&mut Row<'_>)) -> i32 {
    let at = usize::try_from(n).expect("mission owners text: a negative position");
    let mut row = Row::begin(&mut out[at..]);
    part(&mut row);
    n + row.length()
}

/// The claims as the rows compare them: a hash of (cue, slot) in table order, then the active missions of slots
/// 2..N (mpp_owners_hash).
pub fn owners_hash() -> u64 {
    let mut h = FNV_BASIS;
    for i in 0..STATE.count.get() as usize {
        let claim = STATE.owners.at(i);
        let key = claim.cue.wrapping_mul(31).wrapping_add(u64::from(claim.slot));
        h = (h ^ c_api::mix(key)).wrapping_mul(FNV_PRIME);
    }
    for k in 2..=SLOTS_U32 {
        let active = STATE.active.at(k as usize);
        if active != 0 {
            let key = active.wrapping_mul(31).wrapping_add(u64::from(k)).wrapping_add(ACTIVE_HASH_SALT);
            h = (h ^ c_api::mix(key)).wrapping_mul(FNV_PRIME);
        }
    }
    h
}

/// The table as one line for the join package; 0 when there is no room (mpp_state).
pub fn state(out: &mut [u8]) -> i32 {
    let cap = out.len();
    let fits = |n: i32| n > 0 && (n as usize) < cap;
    let mut n = text_write(out, 0, |row| {
        row.append_text("v2|");
    });
    let mut i = 0;
    while fits(n) && i < STATE.count.get() as usize {
        let claim = STATE.owners.at(i);
        n = text_write(out, n, |row| {
            row.append_text(if i != 0 { "," } else { "" }).append_uint(claim.slot).append_char(b':');
            row.format_u64(c"%llx", claim.cue);
        });
        i += 1;
    }
    if fits(n) {
        n = text_write(out, n, |row| {
            row.append_text("|");
        });
    }
    let mut listed = 0;
    let mut k = 2;
    while fits(n) && k <= SLOTS_U32 {
        let active = STATE.active.at(k as usize);
        if active != 0 {
            let first = listed == 0;
            listed += 1;
            n = text_write(out, n, |row| {
                row.append_text(if first { "" } else { "," }).append_uint(k).append_char(b':');
                row.format_u64(c"%llx", active);
            });
        }
        k += 1;
    }
    if fits(n) { n } else { 0 }
}
