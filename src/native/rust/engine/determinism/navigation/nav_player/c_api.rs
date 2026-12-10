//! What the C unit sees of player navigation upkeep while C code still reads it (tools/dev/rust_shell.py). The
//! hook X4 calls through the controller's entry, its pins and the entry check stay C (c_kept.h, c_kept_pins.h).
use x4::Address;
use x4::c::{Opaque, Volatile, Word, c_char, c_int, c_uint, flag, row};
use x4::data::player_controller;

use super::state::STATE;
use super::types::{Branch, CadenceSample, ShipState};
use super::{
    branch_resolve, entry_verify, lua_export, player_arm, player_restore, status_write, upkeep_apply,
};

/// PlayerController::vfunc33, the frame update (C's nav_player_fn).
pub type UpkeepFn = extern "C" fn(Opaque, f64);
/// The controller's assist query (C's nav_player_assist_fn).
pub type AssistFn = extern "C" fn(Opaque, u8) -> u8;

/// The saved key of a runtime ID, 0 when none (C's world_identity_key; its class is not used here).
pub fn world_identity_key(runtime: u64) -> u64 {
    let mut klass: c_uint = 0;
    world_identity_key_c(runtime, &mut klass)
}

/// nav_cadence's sample of the controller now; false when it has none.
pub fn nav_cadence_read(controller: Address, sample: &mut CadenceSample) -> bool {
    nav_cadence_read_c(controller, sample) != 0
}

/// Two refresh states are the same (nav_cadence's compare).
pub fn nav_cadence_state_same(a: &ShipState, b: &ShipState) -> bool {
    nav_cadence_state_same_c(a, b) != 0
}

/// C's nav_player_run for the kept C hook and the tests.
fn run_c(original: Option<UpkeepFn>, object: Opaque, time: f64, rng: *const u64) {
    upkeep_apply::run(
        original.expect("nav_player_run: original"),
        object,
        time,
        Word::from_c(rng.cast_mut()),
    );
}

/// C's nav_player_branch_of: the branch's value, -1 when unreadable.
fn branch_c(object: Opaque) -> c_int {
    branch_resolve::branch_of(Address::new(object.value())).map_or(-1, Branch::value)
}

x4::c_api! {
    module "determinism/navigation/nav_player" prefix x4navp;
    state {
        nav_player_installed: c_int = STATE.installed;
        nav_player_restored: c_int = STATE.restored;
        nav_player_seen: c_int = STATE.seen;
        nav_player_calls: Volatile<i64> = STATE.calls;
        nav_player_failures: Volatile<i64> = STATE.failures;
        nav_player_admitted: u64 = STATE.counts.admitted;
        nav_player_manual: u64 = STATE.counts.manual;
        nav_player_parked: u64 = STATE.counts.parked;
        nav_player_scoped: u64 = STATE.counts.scoped;
        nav_player_unscoped: u64 = STATE.counts.unscoped;
        nav_player_drawn: u64 = STATE.counts.drawn;
        nav_player_rows: u64 = STATE.counts.rows;
        nav_player_unmapped: u64 = STATE.counts.unmapped;
        nav_player_assist_override: Option<extern "C" fn(Opaque, u8) -> u8> = STATE.assist_override;
        nav_player_tick: u64 = STATE.tick;
        nav_player_frame_admitted: u64 = STATE.frame_admitted;
        nav_player_original_override: Option<extern "C" fn(Opaque, f64)> = STATE.original_override;
        nav_player_stage: *const c_char = STATE.stage;
    }
    functions {
        fn nav_player_arm() -> c_int = flag(player_arm::arm());
        fn nav_player_branch_of(object: Opaque) -> c_int = branch_c(object);
        fn nav_player_check() -> c_int = flag(entry_verify::check());
        fn nav_player_restore() = player_restore::restore();
        fn nav_player_run(original: Option<extern "C" fn(Opaque, f64)>, object: Opaque, time: f64, rng: *const u64) =
            run_c(original, object, time, rng);
        fn nav_player_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_nav_player = lua_export::nav_player;
        lua_nav_player_status = lua_export::nav_player_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn boot_mode() -> c_int = "boot_mode";
        fn boot_phase() -> c_int = "boot_phase";
        fn ui_thread() -> u32 = "ui_thread";
        fn accept_ui() -> c_int = "accept_ui()";
        fn nav_cadence_installed() -> c_int = "nav_cadence_installed";
        fn pins() -> c_int = "nav_player_pins()";
        fn owned() -> c_int = "nav_player_owned()";
        fn entry_to_hook() -> c_int =
            "script_rng_slot_swap(NAV_PLAYER_ENTRY, X4P(NAV_PLAYER_MOVE), (void *)nav_player_move)";
        fn entry_to_x4() -> c_int =
            "script_rng_slot_swap(NAV_PLAYER_ENTRY, (void *)nav_player_move, X4P(NAV_PLAYER_MOVE))";
        fn actor_all_ship_depth() -> c_uint = "actor_all_ship_depth";
        fn world_identity_key_c(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn world_identity_lookup(runtime: u64) -> u64 = "world_identity_lookup(runtime)";
        fn nav_cadence_watch_count() -> c_uint = "nav_cadence_watch_count";
        fn nav_cadence_watch_id(i: c_uint) -> u64 = "nav_cadence_watch_ids[i]";
        fn nav_cadence_read_c(controller: Address, sample: &mut CadenceSample) -> c_int =
            "nav_cadence_read(controller, sample)";
        fn nav_cadence_enter(controller: Address, time: f64, sample: &mut CadenceSample) =
            "nav_cadence_enter(controller, time, sample)";
        fn nav_cadence_leave(controller: Address, sample: &CadenceSample) = "nav_cadence_leave(controller, sample, 1, 0)";
        fn nav_cadence_fixture_state(controller: Address, sample: &CadenceSample, out: &mut ShipState) =
            "nav_cadence_fixture_state(controller, sample, out)";
        fn nav_cadence_state_same_c(a: &ShipState, b: &ShipState) -> c_int = "nav_cadence_state_same(a, b)";
        fn nav_cadence_push(actor: c_uint, key: u64, now: &ShipState) = "nav_cadence_push(actor, key, now)";
    }
    constants {
        NAV_PLAYER_MANUAL = Branch::Manual.value();
        NAV_PLAYER_PARKED = Branch::Parked.value();
        NAV_PLAYER_AUTOPILOTED = Branch::Autopiloted.value();
        NAV_PLAYER_ASSIST_SLOT = player_controller::proposed::slot::ASSIST_ACTIVE.0;
    }
    layouts {
        type nav_cadence_sample = CadenceSample {
            time: time, params: params, probe: probe, params_on: params_on, probe_on: probe_on, valid: valid
        };
        type nav_cadence_state = ShipState {
            tick: tick, params: params, probe: probe, attention: attention, behaviour: behaviour,
            params_on: params_on, probe_on: probe_on, probe_present: probe_present, body: body,
            zone_scene: zone_scene, avoid: avoid
        };
    }
    c_includes {
        "determinism/navigation/nav_player/c_kept_pins.h";
        "determinism/navigation/nav_player/c_kept.h";
    }
}
