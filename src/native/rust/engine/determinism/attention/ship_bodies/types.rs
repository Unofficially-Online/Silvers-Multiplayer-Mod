//! The module's numbers and the bytes it writes (C's ship_bodies/types.h and the stub emitters).

/// Stop reason when a patched site is lost (check=site_lost).
pub const STOP_REASON: u32 = 228;
/// Our stub page's size.
pub const PAGE_BYTES: usize = 0x1000;
/// The second (far) stub's offset on the page.
pub const FAR_STUB_OFFSET: u32 = 0x80;
/// The page search's step: 64 KiB (the allocation granularity).
pub const SEARCH_STEP: usize = 0x1_0000;
/// The page search's span from the slot's rounded entry (C's loop bound).
pub const SEARCH_SPAN: usize = 0x6000_0000;
/// Room kept from each end of a rel32 between the page and slot 876 (C's `INT32_MIN + 0x10000 < d < INT32_MAX -
/// 0x10000`).
pub const REACH_SPARE: i64 = 0x1_0000;

/// The anchor-zone site's bytes: `cmp rbx, rdi; je no` (9 bytes).
pub const ZONE_ORIGINAL: [u8; ZONE_SITE_BYTES] = [0x48, 0x3b, 0xdf, 0x0f, 0x84, 0xb8, 0xfe, 0xff, 0xff];
/// The far site's bytes: `ja no` (6 bytes).
pub const FAR_ORIGINAL: [u8; FAR_SITE_BYTES] = [0x0f, 0x87, 0x80, 0xfd, 0xff, 0xff];
/// The anchor-zone site's length.
pub const ZONE_SITE_BYTES: usize = 9;
/// The far site's length.
pub const FAR_SITE_BYTES: usize = 6;

/// `jmp rel32`'s length, a site's first patched bytes.
pub const REL32_JUMP_BYTES: usize = 5;
/// The 4-byte `nop dword [rax+0]` after the zone site's jump.
pub const NOP4: [u8; 4] = [0x0f, 0x1f, 0x40, 0x00];
/// The 1-byte `nop` after the far site's jump.
pub const NOP: u8 = 0x90;
/// `jmp [rip+0]` before an absolute 8-byte target.
pub const JUMP_ABSOLUTE_HEAD: [u8; 6] = [0xff, 0x25, 0x00, 0x00, 0x00, 0x00];
/// `jmp [rip+0]; dq target`.
pub const JUMP_ABSOLUTE_BYTES: usize = 14;

/// The question's head: `sub rsp, 0x20; mov rcx, rsi; mov rax, imm64` (the imm64 follows: the rule's address).
pub const ASK_HEAD: [u8; 9] = [0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xf1, 0x48, 0xb8];
/// The question's tail: `call rax; add rsp, 0x20; test al, al; jnz +14` (over the "no" jump).
pub const ASK_TAIL: [u8; 10] = [0xff, 0xd0, 0x48, 0x83, 0xc4, 0x20, 0x84, 0xc0, 0x75, 0x0e];
/// The question: head, the rule's address, tail, then the "no" and the "yes" jumps.
pub const ASK_BYTES: usize = ASK_HEAD.len() + 8 + ASK_TAIL.len() + 2 * JUMP_ABSOLUTE_BYTES;
/// Stub 1's head: `cmp rbx, rdi` (X4's compare) and `jne` (its 1-byte distance follows).
pub const ZONE_HEAD: [u8; 4] = [0x48, 0x3b, 0xdf, 0x75];
/// Stub 1: X4's compare, `jne goon`, the question, the jump to X4's second test.
pub const ZONE_STUB_BYTES: usize = ZONE_HEAD.len() + 1 + ASK_BYTES + JUMP_ABSOLUTE_BYTES;
/// Stub 2's head: `ja +14` (over the "yes" jump, to the question).
pub const FAR_HEAD: [u8; 2] = [0x77, JUMP_ABSOLUTE_BYTES as u8];
/// Stub 2: `ja question`, the "yes" jump, the question.
pub const FAR_STUB_BYTES: usize = FAR_HEAD.len() + JUMP_ABSOLUTE_BYTES + ASK_BYTES;
