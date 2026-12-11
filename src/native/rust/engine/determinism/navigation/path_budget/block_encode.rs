//! Our block: `cmp rsi, N-1; jb next; jmp cheap`, then int3 to the end. One function holds both, so every rel32
//! reaches (C: pbud_emit).
use super::types::SIZE;

/// `cmp rsi, imm32`.
const COMPARE: [u8; 3] = [0x48, 0x81, 0xfe];
/// `jb rel32`.
const BELOW: [u8; 2] = [0x0f, 0x82];
/// `jmp rel32`.
const JUMP: u8 = 0xe9;
/// `int3`, the filler.
const INT3: u8 = 0xcc;
/// Where `jb`'s distance is counted from: the end of the jb (13 bytes into the block).
const BELOW_END: i32 = 13;
/// Where `jmp`'s distance is counted from: the end of the jmp (18 bytes into the block).
const JUMP_END: i32 = 18;

/// The block for `n` full updates, with the exits `to_next` and `to_cheap` bytes from the block's start.
pub fn encode(n: u32, to_next: i32, to_cheap: i32) -> [u8; SIZE] {
    let limit = n.wrapping_sub(1) as i32;
    let mut out = [INT3; SIZE];
    out[..3].copy_from_slice(&COMPARE);
    out[3..7].copy_from_slice(&limit.to_le_bytes());
    out[7..9].copy_from_slice(&BELOW);
    out[9..13].copy_from_slice(&to_next.wrapping_sub(BELOW_END).to_le_bytes());
    out[13] = JUMP;
    out[14..18].copy_from_slice(&to_cheap.wrapping_sub(JUMP_END).to_le_bytes());
    out
}
