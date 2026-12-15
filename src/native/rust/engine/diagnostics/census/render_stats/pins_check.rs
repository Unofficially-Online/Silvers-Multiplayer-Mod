//! Match the mapped startup bytes and the destinations of the three instructions that use the block.
use x4::data::render_statistics::global::BLOCK;
use x4::data::render_statistics::proposed::EFFECTS_TRIED;
use x4::data::render_statistics::proposed::site::{INCREMENT_OPCODE, INIT_SITE, LOD_INCREMENT_SITE};
use x4::{Address, image};

/// Startup clears the counters from the second word onward. The last four bytes are build dependent.
const INIT: [u8; 13] = [0x41, 0xb8, 0x90, 0x02, 0x00, 0x00, 0x48, 0x8d, 0x0d, 0x77, 0x7a, 0xb3, 0x05];
/// Both counters use an increment with a signed displacement.
const INCREMENT: [u8; 2] = [0xff, 0x05];

/// Read the trailing displacement at the mapped site, then resolve it relative to the mapped end.
pub fn target(base: Address, site: u32, length: u32) -> u32 {
    let at = image::address_in(base, site).offset(length as usize - size_of::<i32>());
    image::rel(site + length, at.load_plain::<i32>())
}

/// All opcode and address checks apply to the same image, including the native test's mapped copy.
pub fn pins(base: Address) -> bool {
    let init = INIT_SITE.rva;
    let lod = LOD_INCREMENT_SITE.rva;
    let effect = INCREMENT_OPCODE.rva;
    !base.is_null()
        && image::bytes_are_in(base, init, image::expect_bytes(init, &INIT))
        && image::bytes_are_in(base, lod, &INCREMENT)
        && image::bytes_are_in(base, effect, &INCREMENT)
        && target(base, init + 6, 7) == BLOCK.rva + 4
        && target(base, lod, 6) == BLOCK.rva + 4
        && target(base, effect, 6) == BLOCK.rva + EFFECTS_TRIED as u32
}
