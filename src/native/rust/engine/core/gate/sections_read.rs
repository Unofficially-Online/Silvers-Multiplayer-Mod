//! The executable sections of an image, from its PE headers in memory: the span the original-byte view needs
//! to look at (every code patch lies in X4's code). Read with ReadProcessMemory, asked of C (a test redirects
//! it).
use x4::Address;

use super::c_api;

/// IMAGE_DOS_HEADER's size and its e_magic ("MZ").
const DOS_HEADER: usize = 64;
/// "MZ".
const DOS_SIGNATURE: u16 = 0x5a4d;
/// e_lfanew: where the NT headers start.
pub(super) const DOS_NEW_HEADER: usize = 0x3c;
/// The farthest e_lfanew taken.
const NEW_HEADER_MAX: i32 = 0x10000;
/// IMAGE_NT_HEADERS64's size.
const NT_HEADERS: usize = 264;
/// "PE\0\0".
const NT_SIGNATURE: u32 = 0x4550;
/// FileHeader.NumberOfSections.
pub(super) const NT_SECTION_COUNT: usize = 6;
/// FileHeader.SizeOfOptionalHeader.
pub(super) const NT_OPTIONAL_SIZE: usize = 20;
/// Where OptionalHeader starts.
pub(super) const NT_OPTIONAL: usize = 24;
/// OptionalHeader.Magic of a 64-bit image.
const OPTIONAL_MAGIC_64: u16 = 0x20b;
/// OptionalHeader.SizeOfImage.
const NT_IMAGE_SIZE: usize = 80;
/// IMAGE_SECTION_HEADER's size.
pub(super) const SECTION: usize = 40;
/// The most section headers read.
const SECTIONS_MAX: usize = 96;
/// A section header's Misc.VirtualSize.
pub(super) const SECTION_VIRTUAL_SIZE: usize = 8;
/// A section header's VirtualAddress.
pub(super) const SECTION_START: usize = 12;
/// A section header's SizeOfRawData.
pub(super) const SECTION_RAW_SIZE: usize = 16;
/// A section header's PointerToRawData: where its bytes start in the file.
pub(super) const SECTION_RAW_START: usize = 20;
/// A section header's Characteristics.
const SECTION_FLAGS: usize = 36;
/// IMAGE_SCN_MEM_EXECUTE.
const SECTION_EXECUTE: u32 = 0x2000_0000;

/// The little-endian u16 at `at` in `bytes`.
fn field_u16(bytes: &[u8], at: usize) -> u16 {
    u16::from_le_bytes([bytes[at], bytes[at + 1]])
}

/// The little-endian u32 at `at` in `bytes`.
fn field_u32(bytes: &[u8], at: usize) -> u32 {
    u32::from_le_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]])
}

/// C's fp_view_exec_span: [lo, hi), the RVAs of the executable sections of the image at `base` (None without
/// readable 64-bit PE headers or such sections).
pub fn exec_span_read(base: Address) -> Option<(u32, u32)> {
    let mut dos = [0u8; DOS_HEADER];
    if base.is_null() || !c_api::process_memory_read(base, &mut dos) || field_u16(&dos, 0) != DOS_SIGNATURE {
        return None;
    }
    let new_header = field_u32(&dos, DOS_NEW_HEADER) as i32;
    if new_header <= 0 || new_header > NEW_HEADER_MAX {
        return None;
    }
    let nt_at = base.offset(new_header as usize);
    let mut nt = [0u8; NT_HEADERS];
    if !c_api::process_memory_read(nt_at, &mut nt)
        || field_u32(&nt, 0) != NT_SIGNATURE
        || field_u16(&nt, NT_OPTIONAL) != OPTIONAL_MAGIC_64
    {
        return None;
    }
    let count = usize::from(field_u16(&nt, NT_SECTION_COUNT));
    if count == 0 || count > SECTIONS_MAX {
        return None;
    }
    let mut sections = [0u8; SECTION * SECTIONS_MAX];
    let headers = &mut sections[..count * SECTION];
    let first = nt_at.offset(NT_OPTIONAL + usize::from(field_u16(&nt, NT_OPTIONAL_SIZE)));
    if !c_api::process_memory_read(first, headers) {
        return None;
    }
    let (mut lo, mut hi) = (u32::MAX, 0u32);
    for section in headers.chunks_exact(SECTION) {
        if field_u32(section, SECTION_FLAGS) & SECTION_EXECUTE == 0 {
            continue;
        }
        let start = field_u32(section, SECTION_START);
        let size = match field_u32(section, SECTION_VIRTUAL_SIZE) {
            0 => field_u32(section, SECTION_RAW_SIZE),
            virtual_size => virtual_size,
        };
        lo = lo.min(start);
        hi = hi.max(start.wrapping_add(size));
    }
    (hi != 0 && hi > lo && hi <= field_u32(&nt, NT_IMAGE_SIZE)).then_some((lo, hi))
}
