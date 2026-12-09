//! This client's escort set, replaced whole (the replay's Lua core hands it over twice a second).
use x4::Ordering;

use super::state::STATE;
use super::types::MAX_ESCORTS;

/// Takes `ids` as the new set (none clears it); false and the old set kept when there are too many. The hooks may
/// read on another thread, so the count goes to 0 first and to the new length last (esc_set).
pub fn set(ids: &[u64]) -> bool {
    if ids.len() > MAX_ESCORTS {
        return false;
    }
    STATE.count.swap(0, Ordering::SeqCst);
    for (slot, id) in STATE.ids.iter().zip(ids) {
        slot.store(*id, Ordering::Relaxed);
    }
    STATE.count.swap(ids.len() as i32, Ordering::SeqCst);
    STATE.sets.fetch_add(1, Ordering::SeqCst);
    true
}
