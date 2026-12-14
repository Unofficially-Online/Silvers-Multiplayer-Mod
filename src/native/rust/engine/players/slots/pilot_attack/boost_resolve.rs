//! The relation boost's question at 0x520628: is this weapon's shot the player's own (X4's full weight).
use x4::{Address, Ordering, data};

use super::c_api::{self, PILOT_GUNS, PLAYER_SLOTS};
use super::state::STATE;

/// The controller's own answer (its vfunc: a player's controller), false when its vtable or entry is unreadable
/// or NULL.
fn players_controller(controller: Address) -> bool {
    let Some(vtable) = controller.read::<Address>() else { return false };
    if vtable.is_null() {
        return false;
    }
    let entry = vtable.offset(data::shoot_controller::proposed::slot::IS_PLAYER.offset()).read::<Address>();
    match entry.and_then(|entry| entry.as_c_fn::<c_api::ManualFn>()) {
        Some(is_player) => c_api::call_manual(is_player, controller) != 0,
        None => false,
    }
}

/// A gun the fire lease holds for the slot whose ship is `attacker`, with the lease's controller on it: the slot
/// (1..N), 0 none (the lease part of patk_manual).
fn leased_slot(weapon: Address, controller: Address, attacker: Address) -> u32 {
    let slots = c_api::slot_count().min(PLAYER_SLOTS as u32);
    for i in 0..slots {
        if c_api::fire_leased(i) == 0 || c_api::slot_object(i) != attacker {
            continue;
        }
        let guns = c_api::fire_gun_count(i).min(PILOT_GUNS as u32);
        for g in 0..guns {
            if c_api::gun_object(i, g) == weapon && c_api::gun_controller(i, g) == controller {
                return i + 1;
            }
        }
    }
    0
}

/// 1 when the weapon's shot is the player's own: X4's answer first, else a slot player's aimed gun of the fire
/// lease on the attacker; 0 a stray shot (patk_manual).
pub fn manual(weapon: Address, attacker: Address) -> u8 {
    let controller = if weapon.is_null() {
        None
    } else {
        weapon.offset(data::weapon::SHOOT_CONTROLLER).read::<Address>().filter(|c| !c.is_null())
    };
    let Some(controller) = controller else {
        STATE.counts.stray.fetch_add(1, Ordering::SeqCst);
        return 0;
    };
    if players_controller(controller) {
        STATE.counts.boost[0].fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    if !attacker.is_null() && c_api::fire_is_mindless(controller) != 0 {
        let slot = leased_slot(weapon, controller, attacker);
        if slot != 0 {
            STATE.counts.boost[slot as usize].fetch_add(1, Ordering::SeqCst);
            return 1;
        }
    }
    STATE.counts.stray.fetch_add(1, Ordering::SeqCst);
    0
}
