//! Path budget: the pathing pass limits each batch by a count of agents, not by wall-clock time, so which agents
//! get a full update no longer depends on each PC's speed. UpdateBatch's clock block becomes `cmp rsi, N-1; jb
//! next; jmp cheap`, written with every other thread frozen and none inside the block. Stop 176. On in every
//! session: native_gate_path_budget = 100 (needs native_gate_serial_pathing). Kept C: the thread freezer.
//! History: docs/native/history/path_budget.md. C twin: determinism/navigation/path_budget.h.

pub mod c_api;

mod block_arm;
mod block_encode;
mod block_restore;
mod block_verify;
mod block_write;
mod lua_export;
mod state;
mod status_write;
mod types;
mod view_restore;
