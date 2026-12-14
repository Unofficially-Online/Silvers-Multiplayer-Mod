//! The four flush calls, the code before each, the stub and page sizes (C's players/player_gone/types.h, kept
//! in C for the module's test).
use x4::c::Opaque;
use x4::data::player::proposed::site;
use x4::facts::Site;

/// The calls X4's flushes make to U::Player's hand-over (0x719e90), in C's order (pgone_sites).
pub const SITES: [&Site; 4] = [
    &site::TRADE_SUBSCRIPTION_FLUSH_CALL,
    &site::SCAN_MEMORY_FLUSH_CALL,
    &site::LONG_RANGE_SCAN_MEMORY_FLUSH_CALL,
    &site::CONTROL_PANEL_HACK_MEMORY_FLUSH_CALL,
];
/// The bytes of one stub (`jmp [rip+0]; dq pgone_call`, padded).
pub const STUB: u32 = 16;
/// The stub page.
pub const PAGE: usize = 0x1000;
/// Skips that write an EXIT_NOTE line to the crash note.
pub const NOTES: i64 = 4;
/// The code each call is checked against, from site - 0x18: `lea rcx,[rax+0x230]; jne +7`.
pub const HEAD: [u8; 9] = [0x48, 0x8d, 0x88, 0x30, 0x02, 0x00, 0x00, 0x75, 0x07];
/// Then `lea rcx,[rip+d32]` (its displacement not checked).
pub const LEA_RCX: [u8; 3] = [0x48, 0x8d, 0x0d];
/// Then `lea rdx,[rsp+0x20]; mov rcx,[rcx]`.
pub const MID: [u8; 8] = [0x48, 0x8d, 0x54, 0x24, 0x20, 0x48, 0x8b, 0x09];
/// How far before the call the checked code starts.
pub const BEFORE: u32 = 0x18;
/// `call rel32`'s opcode.
pub const CALL: u8 = 0xe8;
/// The bytes of `call rel32`.
pub const CALL_BYTES: usize = 5;
/// X4's hand-over: (player, objects) (C's pgone_fn).
pub type HandFn = extern "C" fn(Opaque, Opaque);

/// What a site holds (C's pgone_site_state answers 0, 1, -1).
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum SiteState {
    /// X4's call to its hand-over.
    X4s,
    /// Our call to the site's stub.
    Ours,
    /// Anything else, or not the expected code before it.
    Other,
}

impl SiteState {
    /// C's number for it.
    pub fn number(self) -> i32 {
        match self {
            SiteState::X4s => 0,
            SiteState::Ours => 1,
            SiteState::Other => -1,
        }
    }
}
