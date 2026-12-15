//! The UI guard's question for a claimed entry called in a local phase: a recorded export becomes a row of the
//! open click, a Drop of this client's own player becomes the family's event; nothing runs here.
use x4::c::Word;
use x4::{Address, CText, data, image, os};

use super::c_api::{self, EMPTY_PIECE};
use super::drops_encode::drop_events;
use super::records_write::record_call;
use super::state::{STATE, bump};
use super::types::{CALLS, DROP_EVENTS};

/// The runtime ID of the player the menus see on this client (X4's own player), 0 when unreadable; C's reads
/// through the universe global, each a guarded read, the last one into `own` as it stands.
fn own_player_id() -> u64 {
    let mut own = [0u64];
    let global = image::address_in(c_api::image_base(), data::universe::global::INSTANCE.rva);
    if let Some(universe) = global.read::<Address>()
        && !universe.is_null()
        && let Some(player) = universe.offset(data::universe::PLAYER.offset).read::<Address>()
        && !player.is_null()
    {
        let _ = player.offset(data::component::RUNTIME_ID.offset).read_slice(&mut own);
    }
    own[0]
}

/// A claimed entry called in a local phase: 1 = answered here (`ret` is the menu's answer), 0 = the guard's own
/// rule (uiinv_claim_decide).
pub fn claim_decide(index: u32, frame: Address, ret: Word<u64>) -> i32 {
    ret.set(0);
    if !STATE.armed.is_set() {
        return 0;
    }
    for c in 0..CALLS {
        if index != STATE.call_index.at(c) {
            continue;
        }
        if !STATE.scope_open.is_set() || os::thread_id() != c_api::ui_thread() {
            return 0; // no click of this family: the guard's own rule
        }
        if record_call(c, frame) {
            bump(&STATE.counts.recorded);
            ret.set(u64::from(c_api::call_answer(c)));
        } else {
            STATE.record_lost.set(true);
        }
        return 1; // nothing runs here
    }
    if index != STATE.drop_index.get() {
        return 0;
    }
    let mut pieces = [EMPTY_PIECE; DROP_EVENTS];
    let mut why = c"not_capturing";
    let mut n = 0;
    let entity = c_api::guard_arg(frame, 0);
    // A person's click on this client: the entity is the player the menus see.
    let own = own_player_id();
    if c_api::native_live() == 0 || c_api::capturing() == 0 {
        why = c"not_capturing";
    } else if c_api::capture_slot() != 1 && c_api::missions_per_player() == 0 {
        why = c"needs_missions_per_player";
    } else if own == 0 || entity != own {
        why = c"not_the_player";
    } else {
        let lockbox = Address::new(c_api::guard_arg(frame, 1) as usize);
        let wares = Address::new(c_api::guard_arg(frame, 2) as usize);
        let count = c_api::guard_arg(frame, 3) & 0xffff_ffff;
        match drop_events(lockbox, wares, count, &mut pieces) {
            Ok(length) => n = length,
            Err(reason) => why = reason,
        }
    }
    if n != 0 && c_api::queue_fits(n as u32) == 0 {
        why = c"queue_full";
        n = 0;
    }
    if n != 0 && pieces[..n].iter().all(|piece| c_api::push(&piece.data[..piece.length as usize]) != 0) {
        if n > 1 {
            STATE.counts.drop_parts.fetch_add((n - 1) as i64, x4::Ordering::SeqCst);
        }
        bump(&STATE.counts.drops_captured);
        ret.set(1);
        return 1;
    }
    bump(&STATE.counts.drops_refused);
    if n == 0 {
        c_api::note_refusal(CText::of(c"DropInventory"), CText::of(why)); // a refused push noted itself
    }
    1 // refused here: X4's DropInventory does not run on one client
}
