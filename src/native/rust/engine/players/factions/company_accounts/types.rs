//! Company accounts' own numbers: the stub page's layout, the sites' lengths, the page search's reach, and the x86
//! encodings of the three destination stubs (our code, not X4's).
use x4::data::container;

/// Our near page's size (C's VirtualAlloc and protection of 0x1000).
pub const PAGE_BYTES: usize = 0x1000;
/// The bytes of the page filled with `int3` before the stubs are written (C's memset of 0xa0).
pub const FILLED_BYTES: u32 = 0xa0;
/// The page search's span: probes stop before this distance (C's `distance < 0x70000000`).
pub const SEARCH_SPAN: usize = 0x7000_0000;
/// A page must stay this far inside a rel32's reach of the owner update and the account hand-over.
pub const REACH_MARGIN: i64 = 0x100_0000;

/// The jump to our owner answer, at the page's start (the owner calls A and B call it).
pub const STUB_OWNER: u32 = 0;
/// The stub that loads the destination into rdx (the owner update's destination, CACC_STUB_DEST_RDX).
pub const STUB_DEST_RDX: u32 = 0x20;
/// The stub that loads the destination into rbx when X4's compare said equal (CACC_STUB_DEST_RBX).
pub const STUB_DEST_RBX: u32 = 0x40;
/// The jump to our real-owner answer (the surplus hand-over's owner call, CACC_STUB_OWNER_REAL).
pub const STUB_OWNER_REAL: u32 = 0x60;
/// The stub that loads the destination into rcx (the surplus hand-over's destination, CACC_STUB_DEST_RCX).
pub const STUB_DEST_RCX: u32 = 0x80;

/// An owner call's length (`ff 90/92 20 16 00 00`: call [reg+0x1620], slot 708).
pub const OWNER_CALL_BYTES: usize = 6;
/// The owner update's destination load (`48 8b 15 rel32`: mov rdx,[g_PlayerFaction]).
pub const A_DEST_BYTES: usize = 7;
/// The account hand-over's destination move (`48 0f 44 1d rel32`: cmove rbx,[g_PlayerFaction]).
pub const B_DEST_BYTES: usize = 8;
/// The surplus hand-over's destination load (`48 8b 0d rel32`: mov rcx,[g_PlayerFaction]).
pub const C_DEST_BYTES: usize = 7;
/// The owner update's region checked before any write (C's sizeof(cacc_a_bytes)).
pub const A_REGION_BYTES: usize = container::proposed::pin::OWNER_UPDATE_PLAYER_OWNER_TEST.size as usize;
/// The account hand-over's region (C's sizeof(cacc_b_bytes)).
pub const B_REGION_BYTES: usize = container::proposed::pin::ACCOUNT_HANDOVER_PLAYER_OWNER_TEST.size as usize;
/// The surplus hand-over's region (C's sizeof(cacc_c_bytes)).
pub const C_REGION_BYTES: usize = container::proposed::pin::SURPLUS_HANDOVER_PLAYER_OWNER_TEST.size as usize;

/// A destination stub without its condition: `mov reg, imm64` (2 bytes), the cell's address, `mov reg, [reg]`, `ret`.
pub const LOAD_STUB_BYTES: usize = 14;
/// `mov rcx, imm64`'s opcode bytes.
pub const MOV_RCX_IMM64: [u8; 2] = [0x48, 0xb9];
/// `mov rcx, [rcx]`.
pub const LOAD_RCX: [u8; 3] = [0x48, 0x8b, 0x09];
/// `mov rdx, imm64`'s opcode bytes.
pub const MOV_RDX_IMM64: [u8; 2] = [0x48, 0xba];
/// `mov rdx, [rdx]`.
pub const LOAD_RDX: [u8; 3] = [0x48, 0x8b, 0x12];
/// `jne +13`: past the rbx stub's load to its `ret` when X4's compare said not equal (X4's cmove does not move).
pub const JNE_PAST_LOAD: [u8; 2] = [0x75, 0x0d];
/// `mov rbx, imm64`'s opcode bytes.
pub const MOV_RBX_IMM64: [u8; 2] = [0x48, 0xbb];
/// `mov rbx, [rbx]`.
pub const LOAD_RBX: [u8; 3] = [0x48, 0x8b, 0x1b];
/// `ret`.
pub const RET: u8 = 0xc3;
/// `nop`, what fills a site past our 5-byte call.
pub const NOP: u8 = 0x90;
