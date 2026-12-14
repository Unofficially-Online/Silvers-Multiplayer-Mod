//! The note of each step's cursor read: which controller read it and when.
use x4::Address;

use super::c_api::stats_issued;
use super::state::STATE;

/// X4's cursor read of `controller` just ran (main thread): keep it, with its vtable, for the seal (pfresh_note).
/// C's read_local writes the vtable word in place, partly on a failing read; the controller is kept only on success.
pub fn note(controller: Address) {
    let mut word = STATE.vtable.get().value().to_le_bytes();
    let ok = controller.read_into(&mut word);
    STATE.vtable.set(Address::new(usize::from_le_bytes(word)));
    STATE.controller.set(if ok { controller } else { Address::NULL });
    STATE.tick.set(stats_issued());
}
