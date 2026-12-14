//! The generated thread start address has no digest. The other two full pins are in the facts.
use x4::data::thread;
use x4::mem;

/// Verify the start hook's original 81 bytes.
pub fn start_pinned() -> bool {
    mem::hash_ok_at(
        thread::proposed::function::START_HOOK.address(),
        81,
        c"751bc3b0baf522294d6d0267de55e00ac2f3a5b86471977f4b9ddf4427ed88f8",
    )
}
