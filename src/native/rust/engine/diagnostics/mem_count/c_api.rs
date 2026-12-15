//! What the C unit sees of the memory count (its status row, the Lua method), and what it asks of C: the
//! counters the C wrappers keep (diagnostics/mem_count/c_shared.h), read by their C names.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::*;

use super::{lua_export, status_write};

x4::c_api! {
    module "diagnostics/mem_count" prefix x4memc;
    functions {
        fn memory_status(out: *mut c_char, capacity: usize) -> c_int = {
            // C asks the system before it begins the row.
            let process = x4::os::process_memory_ex();
            row(out, capacity, |row| status_write::status(row, process))
        };
    }
    lua {
        lua_memory_status = lua_export::memory_status;
    }
    imports {
        fn keep(owner: *mut void, heap: c_int) = "memc_session_keep(owner, heap)";
        fn track(handle: *mut void) = "(void)memc_track_thread(handle)";
        fn heap_live_bytes() -> i64 = "memc_heap_live";
        fn heap_blocks() -> i64 = "memc_heap_blocks";
        fn heap_in_bytes() -> i64 = "memc_heap_in";
        fn heap_out_bytes() -> i64 = "memc_heap_out";
        fn virtual_live_bytes() -> i64 = "memc_virtual_live";
        fn virtual_regions() -> i64 = "memc_virtual_regions";
    }
}
