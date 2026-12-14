//! Function coverage's view of X4's image: its .text span (a listed entry must lie there) and whether an
//! entry's first 16 bytes still equal X4.exe on disk (a foreign hook patched it otherwise). The section
//! headers are read in place in the mapped image, as C reads them; the file is C's (cov_file, opened once).
use x4::Address;

use super::c_api;
use super::sections_read::{
    DOS_NEW_HEADER, NT_OPTIONAL, NT_OPTIONAL_SIZE, NT_SECTION_COUNT, SECTION, SECTION_RAW_SIZE,
    SECTION_RAW_START, SECTION_START, SECTION_VIRTUAL_SIZE,
};

/// The bytes of an entry compared with the file.
const ENTRY_BYTES: u32 = 16;
/// The longest path GetModuleFileNameW is asked for (C's WCHAR path[32768]).
const PATH_MAX: usize = 32768;
/// A section header's Name with its 0, as C's memcmp(Name, ".text", 6) compares it.
const TEXT_NAME: &[u8; 6] = b".text\0";

/// The section headers of the image at `base`, in place (C's IMAGE_FIRST_SECTION over its NT headers).
fn section_headers(base: Address) -> impl Iterator<Item = Address> {
    let nt = base.offset(base.offset(DOS_NEW_HEADER).load_plain::<i32>() as usize);
    let count = usize::from(nt.offset(NT_SECTION_COUNT).load_plain::<u16>());
    let first = nt.offset(NT_OPTIONAL + usize::from(nt.offset(NT_OPTIONAL_SIZE).load_plain::<u16>()));
    (0..count).map(move |i| first.offset(i * SECTION))
}

/// C's cov_in_text: `address` lies in the image's .text (its bounds found once per image, kept in C's
/// cov_text_*).
pub fn in_text(address: usize) -> bool {
    let image = c_api::image_base();
    if c_api::text_image() != image {
        let text = section_headers(image).find(|section| c_api::bytes_at(*section, 6) == TEXT_NAME);
        let (lo, hi) = text.map_or((0, 0), |section| {
            let lo = image.offset(section.offset(SECTION_START).load_plain::<u32>() as usize);
            (lo.value(), lo.offset(section.offset(SECTION_VIRTUAL_SIZE).load_plain::<u32>() as usize).value())
        });
        c_api::text_span_set(image, lo, hi);
    }
    let (lo, hi) = c_api::text_span();
    (lo..hi).contains(&address)
}

/// C's win_cov_entry_foreign: the 16 bytes at `address` differ from X4.exe's on disk, or cannot be compared
/// (no path, no file, outside every section's file bytes, a short read).
pub fn entry_foreign(address: usize) -> bool {
    if !c_api::exe_opened() {
        let mut path = [0u16; PATH_MAX];
        let n = c_api::module_path(&mut path);
        if n == 0 || n >= PATH_MAX || !c_api::exe_open(&path) {
            return true;
        }
    }
    let image = c_api::image_base();
    let rva = address.wrapping_sub(image.value()) as u32;
    for section in section_headers(image) {
        let start = section.offset(SECTION_START).load_plain::<u32>();
        let raw = section.offset(SECTION_RAW_SIZE).load_plain::<u32>();
        if rva < start || rva.wrapping_add(ENTRY_BYTES) > start.wrapping_add(raw) {
            continue;
        }
        let at = rva.wrapping_sub(start).wrapping_add(section.offset(SECTION_RAW_START).load_plain::<u32>());
        let mut disk = [0u8; ENTRY_BYTES as usize];
        if !c_api::exe_read(at, &mut disk) {
            return true;
        }
        return disk[..] != *c_api::bytes_at(Address::new(address), ENTRY_BYTES);
    }
    true
}
