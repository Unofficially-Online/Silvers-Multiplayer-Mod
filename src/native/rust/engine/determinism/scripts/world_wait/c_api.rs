//! What the C unit sees of world wait while C code still reads it (tools/dev/rust_shell.py): the guard read
//! ai_wait_rng calls, the hooked call X4 makes through the stub (a return-address entry under its C name), the
//! swap, restore, stub and pins checks. The installation state and its lock (c_shared.h), the pin list
//! (world_wait_pins.h), the thunk page, the saved IDs, the script name and ai_wait_rng's keyed call are imports.
use x4::Address;
use x4::c::{Opaque, c_char, c_int, c_uint, flag};

use super::entry_swap::{restore, restore_call, swap};
use super::pins_verify::pins;
use super::thunk_build::{matches, prepare};
use super::types::Guard;
use super::waits_read::guard_read;

/// The saved ID of the entity with `runtime`, 0 when none (world_identity's lookup).
pub fn world_identity_lookup(runtime: u64) -> u64 {
    world_identity_lookup_c(runtime)
}

/// The script name of `context` into `name` (ai.h's ai_script): 0 when unreadable.
pub fn ai_script(context: usize, name: &mut [c_char; 96]) -> u64 {
    ai_script_c(context, name)
}

/// The entry is installed (C's world_wait_installed, c_shared.h).
pub fn installed() -> c_uint {
    installed_c()
}

/// C's world_wait_installed set.
pub fn set_installed(on: c_uint) {
    let _ = set_installed_c(on);
}

/// C's world_wait_restoring set.
pub fn set_restoring(on: c_int) {
    let _ = set_restoring_c(on);
}

/// X4's entry word (C's world_wait_original).
pub fn original() -> u64 {
    original_c()
}

/// Our entry word (C's world_wait_patched).
pub fn patched() -> u64 {
    patched_c()
}

/// world_wait_lock taken exclusively.
pub fn lock() {
    lock_c();
}

/// world_wait_lock released.
pub fn unlock() {
    unlock_c();
}

/// The gate's thunk page (C's `thunk`; NULL before make_thunk).
pub fn thunk_page() -> Address {
    thunk_page_c()
}

/// The hook's address: the return-address entry X4 reaches through the stub.
pub fn restore_call_address() -> Address {
    restore_call_address_c()
}

/// `[at, end)` lies in one committed execute-read region (C's VirtualQuery of `at`).
pub fn region_execute_read(at: Address, end: Address) -> bool {
    region_execute_read_c(at, end) != 0
}

/// The fixed-step branch patch is installed (C's dt_installed).
pub fn dt_installed() -> c_int {
    dt_installed_c()
}

/// Rows of the pin list (world_wait_pins.h).
pub fn pin_count() -> c_uint {
    pin_count_c()
}

/// Row `index`'s rva.
pub fn pin_rva(index: c_uint) -> c_uint {
    pin_rva_c(index)
}

/// Row `index`'s bytes.
pub fn pin_size(index: c_uint) -> c_uint {
    pin_size_c(index)
}

/// Row `index`'s SHA-256 (64 hex digits and a NUL).
pub fn pin_sha(index: c_uint) -> *const c_char {
    pin_sha_c(index)
}

/// ai_wait_rng's keyed call: `original` is X4's Reattach through the stub, `caller` X4's return address.
pub fn ai_wait_call(original: Address, wait: Opaque, exec: Opaque, value: Opaque, caller: usize) -> u8 {
    ai_wait_call_c(original, wait, exec, value, caller)
}

x4::c_api! {
    module "determinism/scripts/world_wait" prefix x4ww;
    functions {
        fn world_wait_guard_read(wait: Opaque, exec: Opaque, value: Opaque, guard: &mut Guard) -> c_int =
            flag(guard_read(wait, exec, value, guard));
        #[return_address] fn world_wait_restore_call(wait: Opaque, exec: Opaque, value: Opaque, ret: Address) -> u8 =
            restore_call(wait, exec, value, ret);
        fn world_wait_swap(expected: u64, value: u64) -> c_int = flag(swap(expected, value));
        fn world_wait_restore() = restore();
        fn world_wait_prepare_thunk(page: Address) = prepare(page);
        fn world_wait_thunk_matches() -> c_int = flag(matches());
        fn world_wait_pins() -> c_int = flag(pins());
    }
    imports {
        fn world_identity_lookup_c(runtime: u64) -> u64 = "world_identity_lookup(runtime)";
        fn ai_script_c(context: usize, name: &mut [c_char; 96]) -> u64 = "ai_script((void *)context, *name)";
        fn installed_c() -> c_uint = "world_wait_installed";
        fn set_installed_c(on: c_uint) -> c_uint = "(world_wait_installed = on)";
        fn set_restoring_c(on: c_int) -> c_int = "(world_wait_restoring = on)";
        fn original_c() -> u64 = "world_wait_original";
        fn patched_c() -> u64 = "world_wait_patched";
        fn lock_c() = "AcquireSRWLockExclusive(&world_wait_lock)";
        fn unlock_c() = "ReleaseSRWLockExclusive(&world_wait_lock)";
        fn thunk_page_c() -> Address = "thunk";
        fn restore_call_address_c() -> Address = "(unsigned char *)(void *)world_wait_restore_call";
        fn region_execute_read_c(at: Address, end: Address) -> c_int =
            "({ MEMORY_BASIC_INFORMATION info; VirtualQuery(at, &info, sizeof(info)) && info.State == MEM_COMMIT && info.Protect == PAGE_EXECUTE_READ && (uintptr_t)info.BaseAddress <= (uintptr_t)at && (uintptr_t)end - (uintptr_t)info.BaseAddress <= info.RegionSize; })";
        fn dt_installed_c() -> c_int = "dt_installed";
        fn pin_count_c() -> c_uint = "(unsigned)(sizeof(world_wait_pin_list) / sizeof(world_wait_pin_list[0]))";
        fn pin_rva_c(index: c_uint) -> c_uint = "world_wait_pin_list[index].rva";
        fn pin_size_c(index: c_uint) -> c_uint = "world_wait_pin_list[index].size";
        fn pin_sha_c(index: c_uint) -> *const c_char = "world_wait_pin_list[index].sha";
        fn ai_wait_call_c(original: Address, wait: Opaque, exec: Opaque, value: Opaque, caller: usize) -> u8 =
            "ai_wait_call((world_wait_fn)(void *)original, wait, exec, value, caller)";
    }
    constants {
        WORLD_WAIT_ENTRY = x4::data::wait_action::function::REATTACH.rva;
        WORLD_WAIT_CALLER = x4::data::ai_director::IMPORT_REATTACH_RETURN;
        WORLD_WAIT_VTABLE = x4::data::wait_action::global::VTABLE.rva;
    }
    layouts {
        type world_wait_guard = Guard {
            exec: exec, value: value, context: context, context_vtable: context_vtable, entity: entity,
            script: script, program: program, begin: begin, end: end, vtable: vtable, lifetime: lifetime,
            runtime: runtime, saved: saved, pc: pc, slot: slot, time: time, version: version, since: since, tag: tag,
            blocking: blocking, listeners: listeners, timeout: timeout, expression: expression, name: name
        };
    }
}
