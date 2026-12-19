//! The restore chain: at the stop every module's sites back, in the order their dependencies need.
use x4::c::is;

use super::c_api::*;
use super::pieces_install::uninstall;

/// pnat_restore: the slot modules, then the near-page modules, then this module's own pieces.
pub fn restore() {
    if !is(armed()) {
        return;
    }
    replay_restore(); // first: its adapter needs the seats
    own_hud_restore(); // the HUD's display scope and its UI entry, before the presentation's
    own_throttle_restore(); // the own throttle's join with own_predict
    aim_restore(); // the Mindless vtable's aim entry
    present_restore(); // the presentation next: its scope needs the seats
    foot_slots_restore(); // the walking update's call site back
    body_restore(); // the slots' bodies off their rooms before the seats go
    teleport_restore(); // a player X4 connected: the cameras back, by X4's own call
    slots_restore(); // slots 2..N next: their seats use the authority patch
    if is(death_armed()) {
        death_restore();
    }
    area_jobs_restore(); // its call site sits on the same near page
    swarm_seed_restore(); // its one byte
    zone_pending_restore(); // its two call sites too
    anim_listeners_restore(); // its call site sits on the same near page
    undock_screen_restore(); // the UI event raise's entry, the same page
    faction_present_restore(); // the "known to" tail jumps, the same page
    company_accounts_restore(); // its four call sites (a page of its own)
    price_owner_restore(); // its modifier sites (a page of its own)
    escort_present_restore(); // the colour test's entry, the map colour's calls
    order_drag_restore(); // the order location's entry
    player_colours_restore(); // the relation answer, elapsed time and map colour entries
    if is(installed())
        || is(aim_installed())
        || is(view_installed())
        || is(foot_installed())
        || is(reload_hold_patched())
    {
        uninstall();
    }
    if is(installed()) {
        set_stage(x4::CText::of(c"restore_refused"));
    }
}
