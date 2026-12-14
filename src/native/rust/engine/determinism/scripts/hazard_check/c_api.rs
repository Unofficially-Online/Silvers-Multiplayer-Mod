//! What the C unit sees of hazard check while C code still reads it (tools/dev/rust_shell.py).
use x4::Address;
use x4::c::*;
use x4::data::player::proposed::pin::{CONSTRUCT_HAZARD_STORES, MOVE_HAZARD_BLOCK};
use x4::data::player::proposed::site::MOVE_HAZARD_CLICK_SOUND_CALL;
use x4::data::player::site::MOVE_POST_ENTERING_ATMOSPHERE_SIGNAL_EVENT_LOAD;
use x4::data::player::{HAZARD_CHECK_DUE, HAZARD_CLICK_DUE, HAZARD_CLICK_INTERVAL, REGION_MUSIC_HOLD};
use x4::data::timer::proposed::function::GET_REAL_TIME;

use super::deadlines_set::set_before_move;
use super::hooks_arm::{arm, reset};
use super::hooks_restore::restore;
use super::hooks_verify::verify;
use super::lua_export;
use super::outcomes_count::count_after_move;
use super::pins_verify::{block_ok, pins};
use super::state::STATE;
use super::status_write::{lists_write, status};
use super::types::INDEXES;

x4::c_api! {
    module "determinism/scripts/hazard_check" prefix x4hzc;
    state {
        hzc_installed: c_int = STATE.installed;
        hzc_restored: c_int = STATE.restored;
        hzc_failures: Volatile<i64> = STATE.failures;
        hzc_calls: u64 = STATE.counters.calls;
        hzc_admitted: u64 = STATE.counters.admitted;
        hzc_blocked: u64 = STATE.counters.blocked;
        hzc_checks: u64 = STATE.counters.checks;
        hzc_warnings: u64 = STATE.counters.warnings;
        hzc_clicks: u64 = STATE.counters.clicks;
        hzc_held: u64 = STATE.counters.held;
        hzc_unreadable: u64 = STATE.counters.unreadable;
        hzc_last_check: u64 = STATE.counters.last_check;
        hzc_set: u64 = STATE.counters.set;
        hzc_index_checks: [u64; 10] = STATE.by_index.checks;
        hzc_index_clicks: [u64; 10] = STATE.by_index.clicks;
        hzc_index_tick: [u64; 10] = STATE.by_index.tick;
        hzc_clock_override: Option<extern "C" fn() -> f64> = STATE.clock_override;
        hzc_stage: *const c_char = STATE.stage;
        hzc_post_original: [u8; 6] = STATE.patches.post_original;
        hzc_post_patched: [u8; 6] = STATE.patches.post_patched;
        hzc_click_original: [u8; 5] = STATE.patches.click_original;
        hzc_click_patched: [u8; 5] = STATE.patches.click_patched;
        hzc_post_ours: c_int = STATE.patches.post_ours;
        hzc_click_ours: c_int = STATE.patches.click_ours;
        hzc_moving: *mut void = STATE.moving;
    }
    functions {
        fn hzc_before(player: *mut void, tick: u64, index: c_uint) =
            set_before_move(Address::new(player as usize), tick, index);
        fn hzc_after(player: *mut void, tick: u64, index: c_uint) =
            count_after_move(Address::new(player as usize), tick, index);
        fn hzc_arm() -> c_int = flag(arm());
        fn hzc_block_ok() -> c_int = flag(block_ok());
        fn hzc_check() -> c_int = flag(verify());
        fn hzc_pins() -> c_int = flag(pins());
        fn hzc_reset() = reset();
        fn hzc_restore() = restore();
        fn hzc_status(out: *mut c_char, capacity: usize) -> c_int = {
            // The lists come first: C leaves `out` untouched when one does not fit (unreachable: they always fit).
            match lists_write() {
                Some(lists) => row(out, capacity, |r| status(r, &lists)),
                None => 0,
            }
        };
    }
    lua {
        lua_hazard_check = lua_export::hazard_check;
        lua_hazard_check_status = lua_export::hazard_check_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn boot_mode() -> c_int = "boot_mode";
        fn boot_phase() -> c_int = "boot_phase";
        fn ui_thread() -> u32 = "ui_thread";
        fn accept_ui() -> c_int = "accept_ui()";
        fn gate_tick_hz() -> c_uint = "gate_tick_hz";
        fn lockstep_mix(x: u64) -> u64 = "lockstep_mix(x)";
        fn pt_installed() -> c_int = "pt_installed";
        fn pt_hazard_install() -> c_int = "(pt_hazard_after = hzc_after, pt_hazard_before = hzc_before, 1)";
        fn pt_hazard_lost() -> c_int =
            "(!pt_installed || pt_hazard_before != hzc_before || pt_hazard_after != hzc_after)";
        fn pt_hazard_remove() -> c_int = "(pt_hazard_before = NULL, pt_hazard_after = NULL, 1)";
    }
    constants {
        HZC_BLOCK = MOVE_HAZARD_BLOCK.rva;
        HZC_BLOCK_SIZE = MOVE_HAZARD_BLOCK.size;
        HZC_INIT = CONSTRUCT_HAZARD_STORES.rva;
        HZC_INIT_SIZE = CONSTRUCT_HAZARD_STORES.size;
        HZC_CLOCK = GET_REAL_TIME.rva;
        HZC_CLOCK_SIZE = GET_REAL_TIME.size;
        HZC_POST_MOVS = MOVE_POST_ENTERING_ATMOSPHERE_SIGNAL_EVENT_LOAD.rva;
        HZC_CLICK_CALL = MOVE_HAZARD_CLICK_SOUND_CALL.rva;
        HZC_DUE = HAZARD_CHECK_DUE;
        HZC_CLICK_DUE = HAZARD_CLICK_DUE;
        HZC_INTERVAL = HAZARD_CLICK_INTERVAL;
        HZC_HOLD = REGION_MUSIC_HOLD;
        HZC_INDEXES = INDEXES;
    }
}
