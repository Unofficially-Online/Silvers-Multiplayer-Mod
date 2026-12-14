//! The MEMORY row: private= ws= peak_ws= (the process; 0 and " process=unread" when the system call failed),
//! then the gate's own heap and virtual memory counters (memory_status).
use x4::Row;
use x4::os::ProcessMemoryEx;

use super::c_api::{
    heap_blocks, heap_in_bytes, heap_live_bytes, heap_out_bytes, virtual_live_bytes, virtual_regions,
};

/// The row, from the process's figures (None: the system call failed) and the C counters, in C's order.
pub fn status(row: &mut Row<'_>, process: Option<ProcessMemoryEx>) {
    row.u64("private", process.map_or(0, |m| m.private_usage));
    row.u64("ws", process.map_or(0, |m| m.working_set));
    row.u64("peak_ws", process.map_or(0, |m| m.peak_working_set));
    row.i64("heap", heap_live_bytes());
    row.i64("heap_n", heap_blocks());
    row.i64("heap_in", heap_in_bytes());
    row.i64("heap_out", heap_out_bytes());
    row.i64("virtual", virtual_live_bytes());
    row.key("virtual_n");
    row.append_i64(virtual_regions());
    row.append_text(if process.is_some() { "" } else { " process=unread" });
}
