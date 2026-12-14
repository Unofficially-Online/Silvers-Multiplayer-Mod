//! The NPC's signals: queued in a slot's scope, posted at the flush outside every scope as X4 posts them, folded
//! into the digest.
use x4::guard::{Filter, catch};
use x4::{Address, CText, Ordering};

use super::state::STATE;
use super::types::{CATEGORY, DUES, Due, FNV_PRIME, HelmSlot, InlineText, PointerText, Signal};
use super::{c_api, fail, slot_served};
use x4::data;

/// The runtime ID of an X4 component, None when unreadable.
fn runtime_id(component: Address) -> Option<u64> {
    component.offset(data::component::RUNTIME_ID.offset).read::<u64>()
}

/// Queues `signal` for `npc` in slot `slot` (posted at the flush); nothing for an unreadable or empty ID
/// (phelm_queue).
pub fn queue(slot: u32, npc: Address, signal: Signal) {
    let helm = &STATE.slots[slot as usize];
    let Some(id) = runtime_id(npc) else { return };
    if id == 0 {
        return;
    }
    let dues = helm.dues.get();
    if dues as usize >= DUES {
        fail(CText::of(c"helm_queue"));
        return;
    }
    helm.dues.set(dues + 1);
    helm.due.set_at(dues as usize, Due { npc, id, kind: signal, pad: 0 });
}

/// The game's script parameter table, None when the game parameters are not there yet.
fn script_parameters() -> Option<Address> {
    let config_at = x4::image::address_in(c_api::image_base(), data::game_parameters::global::INSTANCE.rva);
    match config_at.read::<Address>() {
        Some(config) if !config.is_null() => {
            Some(config.offset(data::game_parameters::proposed::SCRIPT_PARAMETERS))
        }
        _ => None,
    }
}

/// Posts `signal` to `npc` at time `now` as X4 posts a npcstatemachine parameter: true posted (phelm_post).
fn post(npc: Address, signal: Signal, now: f64) -> bool {
    let category = InlineText::of_15(CATEGORY);
    let name = PointerText::of(signal.parameter_name());
    let Some(parameters) = script_parameters() else { return fail(CText::of(c"helm_config")) };
    let found = c_api::parameter_find(parameters, &category, &name);
    if found.is_null() || found.load_plain::<Address>().is_null() {
        return fail(CText::of(c"helm_parameter"));
    }
    let event = c_api::allocate(
        data::object_signalled_event::proposed::SIZE as usize,
        data::object_signalled_event::proposed::ALIGNMENT,
    );
    if event.is_null() {
        return fail(CText::of(c"helm_allocate"));
    }
    let (mut value, mut second, mut third) = (Address::NULL, Address::NULL, Address::NULL);
    c_api::value_copy(&mut value, found.load_plain::<Address>());
    c_api::signal_construct(event, &mut value, &mut second, &mut third);
    c_api::post_event(npc, event, now, true);
    true
}

/// Posts the signals slot `slot` queued in this pass, in the order they came, after its scope closed (outside
/// every scope, frame thread); false failed (phelm_flush).
pub fn flush(slot: u32) -> bool {
    if !slot_served(slot) {
        return true;
    }
    let helm = &STATE.slots[slot as usize];
    let count = helm.dues.get();
    helm.dues.set(0);
    if count == 0 {
        return true;
    }
    if c_api::failed() != 0 {
        return false;
    }
    if c_api::scope_slot() != 0 {
        return fail(CText::of(c"helm_flush_scope"));
    }
    let mut now = 0.0f64;
    if c_api::time_now(&mut now) == 0 {
        return fail(CText::of(c"helm_time"));
    }
    // Each due entry is read again where C reads it through its pointer (PORT-FAQ C10).
    for index in 0..count as usize {
        if runtime_id(helm.due.at(index).npc) != Some(helm.due.at(index).id) {
            helm.kept.fetch_add(1, Ordering::SeqCst);
            continue;
        }
        let posted = catch(Filter::AccessViolation, || {
            let due = helm.due.at(index);
            post(due.npc, due.kind, now)
        });
        match posted {
            Err(_) => return fail(CText::of(c"helm_fault")),
            Ok(false) => return false,
            Ok(true) => {}
        }
        posted_count(helm, helm.due.at(index).kind).fetch_add(1, Ordering::SeqCst);
        let due = helm.due.at(index);
        digest_fold([c_api::issued(), u64::from(slot), due.id, due.kind.value() as u64]);
    }
    true
}

/// The counter of posted signals of `signal`'s kind: left for a leave, returned for a return.
fn posted_count(helm: &HelmSlot, signal: Signal) -> &x4::AtomicI64 {
    if signal == Signal::LEAVE { &helm.left } else { &helm.returned }
}

/// Folds the four words of a posted signal into the digest, byte by byte, low byte first (FNV-1a).
fn digest_fold(words: [u64; 4]) {
    for word in words {
        for byte in word.to_le_bytes() {
            STATE.digest.set((STATE.digest.get() ^ u64::from(byte)).wrapping_mul(FNV_PRIME));
        }
    }
}
