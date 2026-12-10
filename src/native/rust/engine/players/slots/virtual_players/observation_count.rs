//! One observation per admitted frame while 'observe' is armed: the 'construct' spike's part first, then who the
//! player and its PlayerController are, the block's hashes per class, which regions changed, the guard pages and
//! the InputMapping census (retried while the input object settles).
use x4::c::Opaque;
use x4::data::{game_class, player_controller};
use x4::{Address, CText, image, os};

use super::c_api;
use super::census_read;
use super::guard_count::guard_pass;
use super::player_read::player_of;
use super::regions_read::{gather, region_hash};
use super::state::STATE;
use super::types::{ALL_CLASSES, CENSUS_TRIES, FNV_OFFSET, class};

/// The PlayerController the lookup answers when it is one and its fields read (else NULL), and the component it
/// controls as far as it was read.
fn controller_of(base_at: Address) -> (Address, Address, u8) {
    let mut controller = c_api::controller_call(image::address_in(base_at, game_class::global::INSTANCE.rva));
    let (mut component, mut bound) = (Address::NULL, 0u8);
    if !controller.is_null() {
        let vtable = image::address_in(base_at, player_controller::global::VTABLE.rva);
        if c_api::sample_address(controller) != Some(vtable) {
            controller = Address::NULL;
        }
    }
    if !controller.is_null() {
        let read = c_api::sample_address(controller.offset(player_controller::proposed::CONTROLLED.offset));
        if let Some(value) = read {
            component = value;
        }
        let flag =
            read.and_then(|_| c_api::sample_byte(controller.offset(player_controller::proposed::BOUND)));
        match flag {
            Some(value) => bound = value,
            None => controller = Address::NULL,
        }
    }
    (controller, component, bound)
}

/// The block of this pass hashed per class and compared with the last pass, region by region.
fn regions_compare(tick: u64, n: usize) {
    let mut hash = [FNV_OFFSET; class::CLASSES];
    let have_prev = STATE.have_prev.get() != 0;
    let mut at = 0usize;
    STATE.changed_mask.set(0);
    STATE.now.with_mut(|now| {
        STATE.prev.with_mut(|prev| {
            for (i, region) in c_api::regions().iter().enumerate() {
                let (size, cls) = (region.size as usize, usize::from(region.cls));
                hash[cls] = region_hash(region, &now[at..], hash[cls]);
                if have_prev && now[at..at + size] != prev[at..at + size] {
                    STATE.changed_mask.set(STATE.changed_mask.get() | 1u64 << i);
                    if STATE.region_changes.at(i) == 0 {
                        STATE.region_first.set_at(i, tick);
                    }
                    STATE.region_changes.bump_at(i);
                    STATE.region_last.set_at(i, tick);
                    STATE.class_changes.bump_at(cls);
                    if region.cls as u32 == class::CONFIG {
                        STATE.config_changes.bump();
                    }
                }
                at += size;
            }
            STATE.class_hash.store(hash);
            prev[..n].copy_from_slice(&now[..n]);
        });
    });
    STATE.have_prev.set(1);
}

/// One observation (vpl_pass_using; MoveWorker in the tests, the UI thread live): false only when the
/// 'construct' spike failed (the gate stops with its reason).
pub fn pass_using(tick: u64, base_at: Address) -> bool {
    if STATE.armed.get() == 0 {
        return true;
    }
    if !c_api::spike_pass(tick, base_at) {
        return false;
    }
    STATE.passes.bump();
    STATE.last_tick.set(tick);
    let player = player_of(base_at);
    let reentry =
        c_api::sample_byte(image::address_in(base_at, player_controller::global::UPDATE_REENTRY.rva));
    if reentry != Some(0) {
        STATE.reentry_seen.bump();
    }
    if player.is_null() {
        STATE.missing.bump();
        STATE.stage.set(CText::of(c"no_player"));
        STATE.have_prev.set(0);
        return true;
    }
    let (controller, component, bound) = controller_of(base_at);
    if !controller.is_null() && bound == 0 {
        STATE.unbound.bump();
    }
    let seen = STATE.seen_player.get();
    if !seen.is_null()
        && (player.value() != seen.value()
            || controller.value() != STATE.seen_controller.get().value()
            || component.value() != STATE.seen_component.get().value())
    {
        STATE.identity_changes.bump();
    }
    STATE.seen_player.set(Opaque::of_value(player.value()));
    STATE.seen_controller.set(Opaque::of_value(controller.value()));
    STATE.seen_component.set(Opaque::of_value(component.value()));
    let n = STATE.now.with_mut(|now| gather(base_at, player, ALL_CLASSES, now));
    if n < 0 {
        STATE.read_failures.bump();
        STATE.stage.set(CText::of(c"read_failed"));
        STATE.have_prev.set(0);
        return true;
    }
    regions_compare(tick, n as usize);
    guard_pass(base_at);
    let done = STATE.census_done.get();
    if done == 0 && !census_read::take(base_at) {
        STATE.census_failures.bump();
        if STATE.census_failures.get() >= CENSUS_TRIES {
            STATE.census_done.set(-1);
        }
    } else if done == 0 {
        STATE.census_done.set(1);
    }
    let stage = if STATE.config_changes.get() != 0 {
        c"config_changed"
    } else if !controller.is_null() {
        c"observing"
    } else {
        c"no_controller"
    };
    STATE.stage.set(CText::of(stage));
    true
}

/// The pass of an admitted frame (vpl_pass): only on the UI thread, always true when not armed.
pub fn pass(tick: u64) -> bool {
    STATE.armed.get() == 0 || os::thread_id() != c_api::ui_thread() || pass_using(tick, STATE.env.get().base)
}
