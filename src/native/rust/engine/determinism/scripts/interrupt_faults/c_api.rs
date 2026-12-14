//! What the C unit sees of the interrupt faults while C code still reads it (tools/dev/rust_shell.py).
use x4::c::{Volatile, c_char, c_int, c_uint, cstr_bounded};

use super::{
    ROWS_PER_SITE, SCRIPT_NAME_MAX, Site, faults_count as record, state::STATE, status_write as status,
};

x4::c_api! {
    module "determinism/scripts/interrupt_faults" prefix x4ifault;
    state {
        ifault_counts: [Volatile<i64>; 22] = STATE.counts;
        ifault_rows: Volatile<i64> = STATE.rows;
        ifault_total: Volatile<i64> = STATE.total;
        interrupt_dropped: u64 = STATE.interrupt_dropped;
        interrupt_step_dropped: u64 = STATE.step_dropped;
        nested_action_dropped: u64 = STATE.nested_action_dropped;
        npc_action_dropped: u64 = STATE.npc_action_dropped;
    }
    functions {
        fn interrupt_fault(site: c_uint, actor: c_uint, pc: u64, depth: c_uint, script: *const c_char) =
            record::fault(Site(site), actor, pc, depth, || cstr_bounded(script, SCRIPT_NAME_MAX));
        fn ifault_reset() = record::reset();
        fn ifault_status(out: *mut c_char, capacity: usize) -> c_int = x4::c::row(out, capacity, status::status);
        fn ifault_row(index: u64, out: *mut c_char, capacity: usize) -> c_int =
            if status::is_ready(index) { x4::c::row(out, capacity, |row| { status::row(index, row); }) } else { 0 };
    }
    lua {
        lua_interrupt_faults = crate::determinism::scripts::interrupt_faults::lua_export::interrupt_faults;
        lua_interrupt_fault_row = crate::determinism::scripts::interrupt_faults::lua_export::interrupt_fault_row;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn gate_play_mode() -> c_int = "gate_play_mode";
        fn interrupt_seeded() -> c_int = "interrupt_seeded";
        fn count_interrupt_failure() = "InterlockedIncrement64(&interrupt_failures)";
    }
    constants {
        IFAULT_ROWS_PER_SITE = ROWS_PER_SITE;
        IFAULT_ACTION_AFTER = Site::ACTION_AFTER.value();
        IFAULT_ACTION_DEPTH = Site::ACTION_DEPTH.value();
        IFAULT_ACTION_FRAME = Site::ACTION_FRAME.value();
        IFAULT_ACTION_READ = Site::ACTION_READ.value();
        IFAULT_ACTION_RNG = Site::ACTION_RNG.value();
        IFAULT_ACTION_UNWIND = Site::ACTION_UNWIND.value();
        IFAULT_END = Site::END.value();
        IFAULT_EVENT_UNWIND = Site::EVENT_UNWIND.value();
        IFAULT_NPC_AFTER = Site::NPC_AFTER.value();
        IFAULT_NPC_DEPTH = Site::NPC_DEPTH.value();
        IFAULT_NPC_FRAME = Site::NPC_FRAME.value();
        IFAULT_NPC_NAME = Site::NPC_NAME.value();
        IFAULT_NPC_READ = Site::NPC_READ.value();
        IFAULT_NPC_RNG = Site::NPC_RNG.value();
        IFAULT_NPC_UNWIND = Site::NPC_UNWIND.value();
        IFAULT_READ = Site::READ.value();
        IFAULT_STEP_AFTER = Site::STEP_AFTER.value();
        IFAULT_STEP_READ = Site::STEP_READ.value();
        IFAULT_STEP_RNG = Site::STEP_RNG.value();
        IFAULT_STEP_UNWIND = Site::STEP_UNWIND.value();
        IFAULT_THREAD = Site::THREAD.value();
        IFAULT_UNWIND = Site::UNWIND.value();
    }
}
