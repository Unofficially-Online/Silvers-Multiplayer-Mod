//! The bytes C writes on the page: `mov rax, target; jmp rax` (cvc_abs_jump), 12 bytes.

/// The bytes of `mov rax, imm64; jmp rax`.
pub const ABSOLUTE_JUMP: usize = 12;

/// `mov rax, target; jmp rax` (C's cvc_abs_jump: 48 b8, the eight target bytes, ff e0).
pub fn encode_jump(target: usize) -> [u8; ABSOLUTE_JUMP] {
    let mut bytes = [0u8; ABSOLUTE_JUMP];
    bytes[0] = 0x48;
    bytes[1] = 0xb8;
    bytes[2..10].copy_from_slice(&(target as u64).to_le_bytes());
    bytes[10] = 0xff;
    bytes[11] = 0xe0;
    bytes
}
