//! World capture rows: every live identity present now and never captured becomes a permanent row, the rows
//! sorted by ID; a hot joiner's rows the session's capture already held (C's world_created/capture.h).
use x4::crt;

use super::c_api::Finder;
use super::frame_resolve::{fail, present};
use super::live_find::{By, index_slot};
use super::state::STATE;
use super::types::CaptureItem;

/// Append the uncaptured present identities to `items[*count..capacity]`, then sort the rows by saved key unless
/// they already ascend strictly; false when the rows are full (C's created_capture_rows).
pub fn capture_rows(finder: &Finder, items: &mut [CaptureItem], count: &mut u32) -> bool {
    let before = *count;
    let capacity = items.len() as u32;
    let ok = STATE.lock.with_exclusive(|| {
        for i in 0..STATE.live_count.get() as usize {
            let live = STATE.live.get().expect("created_live");
            let mut entry = live.at(i);
            if entry.captured != 0 || !present(finder, entry.runtime).0 {
                continue;
            }
            if *count >= capacity {
                return false;
            }
            items[*count as usize] = CaptureItem::row(entry.runtime, entry.created);
            *count += 1;
            entry.captured = 1;
            live.set_at(i, entry);
        }
        true
    });
    if !ok {
        return fail(x4::CText::of(c"capture_rows_full"));
    }
    if *count > before {
        // A list already strictly ascending is what qsort would give, so it is kept; else it is sorted.
        let rows = &mut items[..*count as usize];
        if !rows.windows(2).all(|pair| pair[0].saved < pair[1].saved) {
            crt::sort(rows, |a, b| if a.saved < b.saved { -1 } else { i32::from(a.saved > b.saved) });
        }
    }
    true
}

/// Mark each key's live entry captured and append its row; the count appended, -1 when the rows are full (C's
/// created_take_rows).
pub fn take_rows(keys: &[u64], items: &mut [CaptureItem], count: &mut u32) -> i32 {
    let capacity = items.len() as u32;
    let mut added = 0;
    STATE.lock.with_exclusive(|| {
        for &key in keys {
            let Some(by_id) = STATE.by_id.get() else {
                break;
            };
            if key == 0 {
                continue;
            }
            let position = by_id.at(index_slot(by_id, By::Id, key) as usize);
            if position == 0 {
                continue;
            }
            let live = STATE.live.get().expect("created_live");
            let mut entry = live.at(position as usize - 1);
            if entry.captured != 0 {
                continue;
            }
            if *count >= capacity {
                added = -1;
                break;
            }
            items[*count as usize] = CaptureItem::row(entry.runtime, entry.created);
            *count += 1;
            entry.captured = 1;
            live.set_at(position as usize - 1, entry);
            added += 1;
        }
    });
    added
}
