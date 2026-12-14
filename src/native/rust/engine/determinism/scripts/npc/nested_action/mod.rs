//! Nested action: the hook on every script action X4 dispatches. ExecState_Run calls each action node through one
//! call site, which now passes here: to the NPC action trace, then the original. Under a fixture actor's interrupt
//! instruction each action gets a row (program shape, position, type, chance, flags, RNG words); the action runs
//! exactly once. Installed with the interrupt hooks (native_gate_interrupt_diag, on in every session).
//! C: determinism/scripts/npc/nested_action.h; card RESHAPE/inventory/port/cards/determinism-scripts-npc-nested_action.md.
//! History: docs/native/history/nested_action.md
mod actions_observe;
mod actions_read;
mod c_api;
mod lua_export;
mod patches_install;
mod state;
mod types;
