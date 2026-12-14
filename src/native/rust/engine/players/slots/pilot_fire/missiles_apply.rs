//! A slot's missile launchers at its soft target while its secondary trigger is held (the UI replay's missile
//! family): each launcher of the secondary group gets the controller the AI's <shoot_at> installs.
use x4::Address;
use x4::data::{missile_launcher, player, ship};

use super::c_api;
use super::guns_read::collect_in;
use super::object_find::find;
use super::state::STATE;
use super::types::{MissileSlot, NO_GROUP};

/// Stops whatever of the slot's launchers shoots (the window is over or the session stops) (pfire_missiles_stop).
fn stop(m: &MissileSlot) {
    let mut l = 0;
    while l < m.count.get() as usize {
        let launcher = &m.launchers[l];
        if find(launcher.runtime.get()) == launcher.object.get() {
            c_api::stop_shooting(launcher.object.get());
        }
        l += 1;
    }
    m.shooting.set(0);
    m.count.set(0);
    STATE.counts.missile_stops.bump();
}

/// The runtime ID of slot `slot`'s (1-based) soft target, 0 for none (pfire_slot_target).
pub fn slot_target(slot: u32) -> u64 {
    let player = c_api::replay_slot_player(slot);
    if player.is_null() {
        return 0;
    }
    player.offset(player::proposed::SOFT_TARGET).read::<u64>().unwrap_or(0)
}

/// Slot `slot`'s (1-based) missiles at tick `tick` (`end`: after the window) (pfire_missiles_tick).
pub fn tick(slot_record: Address, slot: u32, tick: u64, end: bool) {
    let m = &STATE.missiles[slot as usize - 1];
    // In the long-range scan mode the secondary trigger charges the scan (scan_long.h), as in stock.
    let want = !end
        && c_api::stock_fire_tick(slot - 1) == tick
        && c_api::stock_fire2_on(slot - 1)
        && !c_api::scan_long_on(slot);
    let target = if want { slot_target(slot) } else { 0 };
    let object = if target != 0 { find(target) } else { Address::NULL };
    let group = c_api::slot_object(slot_record)
        .offset(ship::proposed::SECONDARY_ACTIVE_GROUP)
        .read::<i32>()
        .unwrap_or(NO_GROUP);
    if want && object.is_null() {
        STATE.counts.missile_no_target.bump();
    }
    if m.shooting.get() != 0
        && (!want || object.is_null() || target != m.target.get() || group != m.group.get())
    {
        stop(m);
    }
    if !want || object.is_null() || m.shooting.get() != 0 {
        return;
    }
    let found = collect_in(
        c_api::slot_object(slot_record),
        ship::proposed::SECONDARY_WEAPON_GROUPS,
        ship::proposed::SECONDARY_ACTIVE_GROUP,
        missile_launcher::global::VTABLE.rva,
    );
    for (launcher, value) in m.launchers.iter().zip(&found.guns[..found.count]) {
        launcher.store(*value);
    }
    m.count.set(found.count as u32);
    if found.count == 0 {
        STATE.counts.missile_empty.bump();
        return;
    }
    let mut l = 0;
    while l < m.count.get() as usize {
        // no further targets: one target, a basic controller
        c_api::shoot_at(m.launchers[l].object.get(), object);
        l += 1;
    }
    m.shooting.set(1);
    m.target.set(target);
    m.group.set(group);
    STATE.counts.missile_starts.bump();
}
