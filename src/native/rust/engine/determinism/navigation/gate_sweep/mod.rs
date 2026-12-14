//! Gate sweep: a ship that passes a gate or an accelerator between two steps is taken through it. After each
//! gate's update the players' ships are measured in the gate's frame; a crossing X4's trigger did not take is
//! handed to X4's own trigger three ticks later, the same on every PC. X4's functions, the pins and the two
//! vtable swaps are a kept C part (c_kept_fns.h, c_kept.h).
//! C: determinism/navigation/gate_sweep.h; card RESHAPE/inventory/port/cards/determinism-gate_sweep.md.
mod c_api;
mod crossings_hand;
mod crossings_note;
mod entries_find;
mod entries_update;
mod lock_take;
mod lua_export;
mod state;
mod status_write;
mod sweep_arm;
mod types;
