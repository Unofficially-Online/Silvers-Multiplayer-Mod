//! The colour code of an object of the set, as the hooks ask it while the probe may rewrite the set.
use x4::Ordering;

use super::state::STATE;
use super::types::MAX_OBJECTS;

/// The code of the object with runtime ID `id`, 0 for every other one (pcol_code_of). The count is read once.
pub fn code_of(id: u64) -> u32 {
    let n = STATE.count.load(Ordering::SeqCst);
    if n <= 0 || id == 0 {
        return 0;
    }
    let n = usize::try_from(n).unwrap_or(0).min(MAX_OBJECTS);
    for i in 0..n {
        if STATE.ids[i].load(Ordering::Relaxed) == id {
            return u32::from(STATE.codes[i].load(Ordering::Relaxed));
        }
    }
    0
}
