//! The tests' own emitter of the request entry's trampoline and dispatch (checked against the real image).

/// The entry's first instruction as X4 has it: mov [rsp+8], rbx.
const PREFIX: [u8; 5] = [0x48, 0x89, 0x5c, 0x24, 0x08];
/// jmp [rip+0], the address in the next 8 bytes.
const JUMP_INDIRECT: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
/// Bytes of the trampoline: the copied instruction, the jump, the continuation.
pub const TRAMPOLINE_BYTES: usize = 19;
/// Bytes of the dispatch: the jump and the target.
pub const DISPATCH_BYTES: usize = 14;

/// The trampoline (the entry's first 5 bytes, then a jump to entry + 5) and the dispatch (a jump to `target`);
/// false and nothing written when the entry does not start as X4's (request_emit_thunks).
pub fn emit(
    trampoline: &mut [u8],
    dispatch: &mut [u8],
    entry: &[u8],
    entry_at: usize,
    target: usize,
) -> bool {
    if entry[..PREFIX.len()] != PREFIX {
        return false;
    }
    trampoline[..5].copy_from_slice(&entry[..5]);
    trampoline[5..11].copy_from_slice(&JUMP_INDIRECT);
    trampoline[11..TRAMPOLINE_BYTES].copy_from_slice(&(entry_at + 5).to_le_bytes());
    dispatch[..6].copy_from_slice(&JUMP_INDIRECT);
    dispatch[6..DISPATCH_BYTES].copy_from_slice(&target.to_le_bytes());
    true
}
