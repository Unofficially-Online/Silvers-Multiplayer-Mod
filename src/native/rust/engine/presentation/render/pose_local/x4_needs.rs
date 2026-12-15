//! What pose local needs of X4 (9.00 RVAs; the running build's through the build table): the undrawn branch of
//! pass 1 in XGfx::SActorCallback's first callback (0x129f680), checked byte for byte before anything is written.
use x4::Address;
use x4::image;
use x4::patch::Anchor;

/// `mov rdi, [rsp+0xb0]` right after the bone-less motion update (call 0x15986a0 at 0x129f75e): our jump goes here.
pub const JUMP_AT: u32 = 0x129f763;
/// X4's bytes there (moved to our page).
pub const STOLEN: [u8; 8] = [0x48, 0x8b, 0xbc, 0x24, 0xb0, 0x00, 0x00, 0x00];
/// Where the normal path goes on (the attachment copy).
pub const RESUME: u32 = 0x129f76b;
/// Past the bounds call (0x1597c80 at 0x129f88b): the bounds written into [+0x230] from the instance's own.
pub const SKIP_TO: u32 = 0x129f890;
/// `cmp byte [rax+0x2cf], 0` (the drawn flag) at 0x129f745: the branch is the one we read.
pub const DRAWN_CHECK_AT: u32 = 0x129f745;
/// Its bytes.
pub const DRAWN_CHECK: [u8; 7] = [0x80, 0xb8, 0xcf, 0x02, 0x00, 0x00, 0x00];
/// The bounds call's set-up and opcode at 0x129f87e (`xor edx,edx; lea r9d,[rdx+1]; lea r8d,[rdx+3]; mov rcx,rsi;
/// call`).
pub const BOUNDS_CALL_AT: u32 = 0x129f87e;
/// Its bytes.
pub const BOUNDS_CALL: [u8; 14] =
    [0x33, 0xd2, 0x44, 0x8d, 0x4a, 0x01, 0x44, 0x8d, 0x42, 0x03, 0x48, 0x8b, 0xce, 0xe8];
/// `movss xmm2, [rsi+0x120]` at SKIP_TO: what runs after the skip reads only rsi and the stack.
pub const AFTER_BOUNDS: [u8; 8] = [0xf3, 0x0f, 0x10, 0x96, 0x20, 0x01, 0x00, 0x00];

/// The address of a 9.00 RVA in the running image.
pub fn at(rva900: u32) -> Address {
    image::address(rva900)
}

/// The running image holds `bytes` at `rva900`.
pub fn holds(rva900: u32, bytes: &[u8]) -> bool {
    let a = at(rva900);
    bytes.iter().enumerate().all(|(k, b)| a.offset(k).read::<u8>() == Some(*b))
}

/// Every byte this module relies on is the pinned build's.
pub fn pins() -> bool {
    !image::base().is_null()
        && holds(JUMP_AT, &STOLEN)
        && holds(DRAWN_CHECK_AT, &DRAWN_CHECK)
        && holds(BOUNDS_CALL_AT, &BOUNDS_CALL)
        && holds(SKIP_TO, &AFTER_BOUNDS)
}

/// The page search starts at the jump.
pub struct Near;

impl Anchor for Near {
    /// Anchor the search at the overwritten branch.
    fn rva(&self) -> u32 {
        JUMP_AT
    }
}
