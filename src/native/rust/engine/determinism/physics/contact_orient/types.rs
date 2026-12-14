//! Contact orient's own numbers and the place record (each number a C macro or enum of contact_orient/types.h,
//! compared with C in c_api.rs's constants; the record is C's corient_site).
use x4::CText;

/// The five places (CORIENT_SITES).
pub const SITES: usize = 5;
/// One stub's room on the page (CORIENT_STUB).
pub const STUB: usize = 0x180;
/// The page's size (CORIENT_PAGE).
pub const PAGE: usize = 0x1000;
/// The gate's stop reason on an unreadable body or a changed site, stub or pin (CORIENT_STOP_REASON).
pub const STOP_REASON: u32 = 219;
/// Not armed (CORIENT_OFF).
pub const OFF: i32 = 0;
/// X4's order kept, counted (CORIENT_OBSERVE).
pub const OBSERVE: i32 = 1;
/// The portable order (CORIENT_ON).
pub const ON: i32 = 2;
/// Every pair the other way round (CORIENT_REVERSE).
pub const REVERSE: i32 = 3;
/// rcx's register number (CR_RCX): the helper's first argument.
pub const RCX: u8 = 1;
/// rdx's register number (CR_RDX): the helper's second argument.
pub const RDX: u8 = 2;
/// The bytes of a place's replaced jump or compare.
pub const PATCH_BYTES: usize = 5;
/// The most bytes a pinned block may have (C's copy of 0x80).
pub const PIN_COPY: usize = 0x80;
/// A rank: the owner has a portable ID.
pub const RANK_PORTABLE: u32 = 0;
/// A rank: the owner is keyed by its runtime ID.
pub const RANK_RUNTIME: u32 = 1;
/// A rank: no owner, the BodyID.
pub const RANK_BODY_ID: u32 = 2;
/// The place whose lookups feed the agree digest (the contact cache's).
pub const CACHE_SITE: u32 = 1;
/// `jmp rel32`.
pub const JUMP_OPCODE: u8 = 0xe9;
/// `int3`.
pub const INT3: u8 = 0xcc;
/// The reach a page keeps from the end of rel32's range (C's `INT32_MIN + 0x1000`, `INT32_MAX - 0x1000`).
pub const REACH_MARGIN: i64 = 0x1000;
/// The stub's frame below its call (the save area), as its unwind entry describes it.
pub const STUB_FRAME: u16 = 0xc0;
/// `sub rsp, 0xc0`'s bytes, counted after the replayed ones for the unwind entry's allocation point.
pub const STUB_ALLOC_AT: u8 = 7;

/// The volatile registers and xmm0-5 saved below rsp (sub rsp,0xc0; mov [rsp+..],reg; movups [rsp+..],xmm).
pub const SAVE: [u8; 93] = [
    0x48, 0x81, 0xec, 0xc0, 0x00, 0x00, 0x00, 0x48, 0x89, 0x84, 0x24, 0x80, 0, 0, 0, 0x48, 0x89, 0x8c, 0x24,
    0x88, 0, 0, 0, 0x48, 0x89, 0x94, 0x24, 0x90, 0, 0, 0, 0x4c, 0x89, 0x84, 0x24, 0x98, 0, 0, 0, 0x4c, 0x89,
    0x8c, 0x24, 0xa0, 0, 0, 0, 0x4c, 0x89, 0x94, 0x24, 0xa8, 0, 0, 0, 0x4c, 0x89, 0x9c, 0x24, 0xb0, 0, 0, 0,
    0x0f, 0x11, 0x44, 0x24, 0x20, 0x0f, 0x11, 0x4c, 0x24, 0x30, 0x0f, 0x11, 0x54, 0x24, 0x40, 0x0f, 0x11,
    0x5c, 0x24, 0x50, 0x0f, 0x11, 0x64, 0x24, 0x60, 0x0f, 0x11, 0x6c, 0x24, 0x70,
];

/// The answer stored, everything restored, CF = the answer's bit 0, the frame dropped with lea (flags kept).
pub const RESTORE: [u8; 110] = [
    0x89, 0x84, 0x24, 0xb8, 0, 0, 0, 0x0f, 0x10, 0x44, 0x24, 0x20, 0x0f, 0x10, 0x4c, 0x24, 0x30, 0x0f, 0x10,
    0x54, 0x24, 0x40, 0x0f, 0x10, 0x5c, 0x24, 0x50, 0x0f, 0x10, 0x64, 0x24, 0x60, 0x0f, 0x10, 0x6c, 0x24,
    0x70, 0x48, 0x8b, 0x84, 0x24, 0x80, 0, 0, 0, 0x48, 0x8b, 0x8c, 0x24, 0x88, 0, 0, 0, 0x48, 0x8b, 0x94,
    0x24, 0x90, 0, 0, 0, 0x4c, 0x8b, 0x84, 0x24, 0x98, 0, 0, 0, 0x4c, 0x8b, 0x8c, 0x24, 0xa0, 0, 0, 0, 0x4c,
    0x8b, 0x94, 0x24, 0xa8, 0, 0, 0, 0x4c, 0x8b, 0x9c, 0x24, 0xb0, 0, 0, 0, 0x0f, 0xba, 0xa4, 0x24, 0xb8, 0,
    0, 0, 0x00, 0x48, 0x8d, 0xa4, 0x24, 0xc0, 0, 0, 0,
];

/// One place (C's corient_site): its name, the jump's RVA, where the stub resumes, a branch place's jae target (0:
/// a cmov place), the registers holding the two bodies, the instructions replayed before the call and after the
/// carry is set, X4's five bytes, and the pinned block around it.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Site {
    /// The place's name.
    pub name: CText,
    /// The 9.00 RVA of the five replaced bytes.
    pub rva: u32,
    /// Where the stub jumps back.
    pub resume: u32,
    /// A branch place's jae target; 0 for a cmov place.
    pub taken: u32,
    /// The register of the body X4's carry calls x (x.ID < y.ID).
    pub x: u8,
    /// The register of the other body.
    pub y: u8,
    /// Bytes replayed before the call.
    pub pre_n: u8,
    /// Bytes replayed after the carry is set.
    pub post_n: u8,
    /// The instructions replayed before the call.
    pub pre: [u8; 8],
    /// The instructions replayed after the carry is set.
    pub post: [u8; 24],
    /// X4's five bytes at the place.
    pub orig: [u8; PATCH_BYTES],
    /// The pinned block's RVA.
    pub pin: u32,
    /// The pinned block's size.
    pub pin_size: u32,
    /// The block's SHA-256 (hex text).
    pub pin_sha: CText,
}
