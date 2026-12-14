//! Whether a component is one of this client's escorts, matched by its runtime ID (both hooks ask first).
use x4::data::component;
use x4::{Address, Ordering};

use super::state::STATE;
use super::types::MAX_ESCORTS;

/// True when `component` is in the escort set; X4 hands both hooks a live component (esc_has).
pub fn is_escort(component: Address) -> bool {
    let n = STATE.count.load(Ordering::SeqCst);
    if n <= 0 || component.is_null() {
        return false;
    }
    let id = component.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
    let mut i = 0;
    while i < n && i < MAX_ESCORTS as i32 {
        if STATE.ids[i as usize].load(Ordering::Relaxed) == id {
            return true;
        }
        i += 1;
    }
    false
}
