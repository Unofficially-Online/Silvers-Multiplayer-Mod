//! The scope pass: every UI frame in this client's own presentation scope, X4's rescan of the scanners holding
//! another zone than the player's, with the simulation's RNG word held around each.
use x4::c::Opaque;
use x4::data::class_id;
use x4::guard::{self, Filter};
use x4::{Address, Ordering};

use super::state::STATE;
use super::types::{DEFER_SECTION, SECTION_PASSES, Scan};
use super::{c_api, manager_read, scanners_find};

/// A fault in X4's code: the module ends on this client (phz_on = 0, faults++).
fn stop_on_fault() {
    STATE.on.set(false);
    STATE.faults.fetch_add(1, Ordering::SeqCst);
}

/// The player's zone and whether it is a highway, under C's guard (AV only); Err on a fault.
fn player_zone(player: Address) -> Result<(Address, bool), guard::Fault> {
    guard::catch(Filter::AccessViolation, || {
        let zone = manager_read::zone_of(player);
        let highway = !zone.is_null() && manager_read::is_class(zone, class_id::proposed::HIGHWAY as i32);
        (zone, highway)
    })
}

/// Whether this pass forces a rescan of every scanner: a section event X4 did not run while the player is in a
/// highway, at most once per SECTION_PASSES passes; a later one stays deferred (C's InterlockedAnd/Or).
fn force_due(highway: bool) -> bool {
    let deferred = c_api::deferred_take();
    if deferred & DEFER_SECTION == 0 || !highway {
        return false;
    }
    let passes = STATE.passes.load(Ordering::SeqCst);
    if passes.wrapping_sub(c_api::forced_pass()) >= i64::from(SECTION_PASSES) {
        return true;
    }
    c_api::deferred_keep_section();
    false
}

/// Every UI frame in this client's own presentation scope (pres_ui_move): rescan the scanners that hold another
/// zone. Only started scanners, only while the manager's player is X4's own (phz_scope_pass).
pub fn scope_pass() {
    if !STATE.on.is_set()
        || c_api::manager_at().is_null()
        || STATE.scan.get().is_null()
        || c_api::pres_open() == 0
    {
        return;
    }
    STATE.passes.fetch_add(1, Ordering::SeqCst);
    let manager_object = match manager_read::manager() {
        Some(manager_object) if !manager_object.is_null() => manager_object,
        _ => {
            STATE.unreadable.fetch_add(1, Ordering::SeqCst);
            return;
        }
    };
    let Some(player) = manager_read::player_of(manager_object) else {
        STATE.unreadable.fetch_add(1, Ordering::SeqCst);
        return;
    };
    if player.is_null() || player != c_api::pslot_p1() {
        STATE.other.fetch_add(1, Ordering::SeqCst);
        return; // not X4's own player: left as it is
    }
    let Ok((zone, highway)) = player_zone(player) else {
        stop_on_fault();
        return;
    };
    if zone.is_null() {
        STATE.nozone.fetch_add(1, Ordering::SeqCst);
        return;
    }
    // A section event X4 did not run: slot k's own highway may have moved on (X4 rescans at each).
    let force = force_due(highway);
    let Some(found) = scanners_find::find(manager_object, zone, force) else {
        STATE.unreadable.fetch_add(1, Ordering::SeqCst);
        return;
    };
    STATE.last_scanners.set(found.scanners_seen);
    if force {
        c_api::set_forced_pass(STATE.passes.load(Ordering::SeqCst));
        c_api::count_forced();
    }
    for i in 0..found.count {
        let source = Opaque::of_value(found.scanners[i].value());
        let rescanned = c_api::with_rng_held(|| {
            // C casts phz_scan at each call (a test may aim it elsewhere between passes).
            let scan = STATE.scan.get().as_c_fn::<Scan>().expect("phz_scan");
            guard::catch(Filter::AccessViolation, || scan(source, Opaque::of_value(player.value())))
        });
        if rescanned.is_err() {
            stop_on_fault();
            return;
        }
        STATE.rescans.fetch_add(1, Ordering::SeqCst);
        STATE.last_from.set(manager_read::id(found.from[i]));
        STATE.last_to.set(manager_read::id(zone));
    }
}
