//! Memory count: the process's memory and the part the gate's own code holds, as one status row (MEMORY).
//! The counters and the counting malloc/free/VirtualAlloc wrappers stay C (diagnostics/mem_count/c_shared.h):
//! every C module calls them by macro. Always on: no switch. History: docs/native/history/mem_count.md
mod c_api;
mod lua_export;
mod status_write;

mod session;
pub(crate) use session::{buffer, heap, start};
