//! Classify protection requests without losing any modifier bits.

/// Size of a Windows page in the gate's address space.
pub const PAGE: usize = 4096;
/// Low byte of a Windows protection word.
pub const ACCESS: u32 = 0xff;
/// Pass through an inaccessible page.
pub const NO_ACCESS: u32 = 1;
/// A read-only request.
pub const READ_ONLY: u32 = 2;
/// Ordinary writable memory.
pub const READ_WRITE: u32 = 4;
/// Writable through a private copy.
pub const WRITE_COPY: u32 = 8;
/// Execute-only access.
pub const EXECUTE: u32 = 16;
/// Readable executable memory.
pub const EXECUTE_READ: u32 = 32;
/// Writable executable memory.
pub const EXECUTE_READ_WRITE: u32 = 64;
/// Executable memory writable through a private copy.
pub const EXECUTE_WRITE_COPY: u32 = 128;
/// Guard requests go to the underlying API.
pub const GUARD: u32 = 256;
/// Access classes with permission to run.
pub const RUN: u32 = EXECUTE | EXECUTE_READ | EXECUTE_READ_WRITE | EXECUTE_WRITE_COPY;
/// Access classes with permission to write.
pub const WRITE: u32 = READ_WRITE | WRITE_COPY | EXECUTE_READ_WRITE | EXECUTE_WRITE_COPY;
/// Windows error for a failed page query during a tracked change.
pub const INVALID_ADDRESS: u32 = 487;

/// Preserve the requested access and its modifiers when adding execution rights.
pub fn with_run(protect: u32) -> u32 {
    let access = match protect & ACCESS {
        READ_WRITE => EXECUTE_READ_WRITE,
        WRITE_COPY => EXECUTE_WRITE_COPY,
        READ_ONLY => EXECUTE_READ,
        other => other,
    };
    (protect & !ACCESS) | access
}

/// Inclusive page range, or no range for a request passed to Windows as written.
pub fn range(address: usize, size: usize, protect: u32, old: usize) -> Option<(usize, usize)> {
    if address == 0 || size == 0 || old == 0 || protect & ACCESS == NO_ACCESS || protect & GUARD != 0 {
        return None;
    }
    let end = address.checked_add(size)?;
    let mask = !(PAGE - 1);
    Some((address & mask, (end - 1) & mask))
}
