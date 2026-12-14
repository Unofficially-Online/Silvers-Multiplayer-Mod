//! The two sites texture find jumps from, the jump's bytes, the stubs' places on our page and the status buffer.
use x4::data::texture_table;

/// The look's length: X4's `mov ebp,[r15+count]` (C's txf_sites[0].size).
pub const LOOK_BYTES: usize = 7;
/// The note's length: X4's `cmp ebx,0xffffff` (C's txf_sites[1].size).
pub const NOTE_BYTES: usize = 6;
/// The bytes kept per site: the longer site (C's `unsigned char txf_patched[2][7]`).
pub const SITE_BYTES: usize = 7;
/// The sites in C's order: the look (0), then the note (1): X4's RVA and the length (C's txf_sites).
pub const SITES: [(u32, usize); 2] = [
    (texture_table::proposed::site::FIND_BY_NAME_LOOP_CODE.rva, LOOK_BYTES),
    (texture_table::proposed::site::FIND_BY_NAME_FOUND_SITE.rva, NOTE_BYTES),
];
/// The look site's index in SITES.
pub const LOOK: usize = 0;
/// The note site's index in SITES.
pub const NOTE: usize = 1;
/// `jmp rel32`'s opcode, the site's first byte while ours.
pub const JMP_REL32: u8 = 0xe9;
/// `nop`, the rest of a site after the jump.
pub const NOP: u8 = 0x90;
/// `jmp rel32`'s length: its displacement counts from the end of it.
pub const JUMP_BYTES: usize = 5;
/// The distance between our two stubs on the page: the look's at 0, the note's at 0x80.
pub const STUB_STRIDE: usize = 0x80;
/// The Lua status method's buffer (`char out[256]`).
pub const STATUS_BYTES: usize = 256;
