//! Interrupt step: one row per script instruction X4 runs inside an observed AI interrupt run (ExecState's step
//! function, its entry patched to our thunk): the instruction's position, type, action, chance and flags and the
//! thread's RNG word before and after, to find which instruction drew differently on two PCs. The instruction
//! runs unchanged. The two row pointers the neighbours share (interrupt_current, interrupt_step_active) stay C.
//! C: determinism/scripts/interrupt_step.h; card RESHAPE/inventory/port/cards/determinism-scripts-interrupt_step.md.
mod c_api;
mod entry_install;
mod lua_export;
mod state;
mod step_observe;
mod step_read;
mod types;
