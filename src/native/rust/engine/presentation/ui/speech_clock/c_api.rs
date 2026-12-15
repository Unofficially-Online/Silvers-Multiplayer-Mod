//! What the C unit sees of the speech clock while C code still reads it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int};

use x4::CText;
use x4::c::{Volatile, flag, row};
use x4::data::timer_base;

use super::state::STATE;
use super::types::{CLOCK_START, SITES};
use super::{clock_arm, clock_read, clock_set, clock_verify, lua_export, pins_verify, status_write};

/// C's `accept_ui()`: the UI may read the gate's rows now.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

x4::c_api! {
    module "presentation/ui/speech_clock" prefix x4sclock;
    state {
        sclock_armed: c_int = STATE.armed;
        sclock_set: c_int = STATE.set;
        sclock_set_tick: u64 = STATE.set_tick;
        sclock_before_bits: u64 = STATE.before_bits;
        sclock_failures: Volatile<i64> = STATE.failures;
        sclock_stage: CText = STATE.stage;
    }
    functions {
        fn sclock_pins() -> c_int = flag(pins_verify::pins());
        fn sclock_again_reset(used: c_int) -> f64 = clock_set::reset(used != 0);
        fn sclock_below(value: f64) -> c_int = flag(clock_verify::below(value));
        fn sclock_read() -> f64 = clock_read::read();
        fn sclock_arm() -> c_int = flag(clock_arm::arm());
        fn sclock_tick() -> c_int = flag(clock_verify::tick());
        fn sclock_frame() = clock_set::frame();
        fn sclock_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_speech_clock = lua_export::speech_clock;
        lua_speech_clock_status = lua_export::speech_clock_status;
    }
    imports {
        fn completed() -> u64 = "stats.completed";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        SCLOCK_CLOCK = timer_base::global::UNPAUSED_REAL_TIME.rva;
        SCLOCK_LOCK = timer_base::global::LOCK.rva;
        SCLOCK_VALUE = CLOCK_START;
        SCLOCK_SITES = SITES;
    }
}
