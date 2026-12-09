//! An image's export table in memory (C's ux_directory, presentation/ui/replay/ui_exports/c_shared.h) and one entry
//! of its function table swapped (ux_set_entry): userdata points three of X4's exports at stubs of ours, ui_exports
//! redirects the UI's. The headers are read with plain loads, as the C reads them (the image is mapped while X4
//! runs; a test hands its own stand-in), and the C's bounds checks are kept exactly, wrapping included.
use core::ffi::{CStr, c_char};
use core::ptr::NonNull;

use crate::address::Address;
use crate::os::{self, VirtualProtect};

/// IMAGE_DOS_SIGNATURE ("MZ").
const DOS_SIGNATURE: u16 = 0x5a4d;
/// sizeof(IMAGE_DOS_HEADER).
const DOS_HEADER_BYTES: usize = 64;
/// IMAGE_DOS_HEADER.e_lfanew.
const DOS_NEW_HEADER: usize = 0x3c;
/// sizeof(IMAGE_NT_HEADERS64).
const NT_HEADERS_BYTES: usize = 264;
/// IMAGE_NT_HEADERS64.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT]: 4 (Signature) + 20 (FileHeader) +
/// 112 (the optional header's fields before its directories).
const NT_EXPORT_DIRECTORY: usize = 136;
/// sizeof(IMAGE_EXPORT_DIRECTORY).
const EXPORT_DIRECTORY_BYTES: usize = 40;
/// IMAGE_EXPORT_DIRECTORY.NumberOfFunctions.
const EXPORT_FUNCTION_COUNT: usize = 20;
/// IMAGE_EXPORT_DIRECTORY.NumberOfNames.
const EXPORT_NAME_COUNT: usize = 24;
/// IMAGE_EXPORT_DIRECTORY.AddressOfFunctions.
const EXPORT_FUNCTIONS: usize = 28;
/// IMAGE_EXPORT_DIRECTORY.AddressOfNames.
const EXPORT_NAMES: usize = 32;
/// IMAGE_EXPORT_DIRECTORY.AddressOfNameOrdinals.
const EXPORT_ORDINALS: usize = 36;

/// The export table of an image in memory: its function table (RVAs), name table (RVAs of 0-ended names) and
/// ordinal table, as ux_directory hands them out.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct ExportTable {
    base: usize,
    size: usize,
    functions: usize,
    names: usize,
    ordinals: usize,
    name_count: u32,
    function_count: u32,
}

impl ExportTable {
    /// ux_directory(base, size): the export directory of the image at `base` (`size` bytes); None where the C answers
    /// 0 (no "MZ", e_lfanew past `size - sizeof(IMAGE_NT_HEADERS64)`, no export directory or one past the image, a
    /// table that does not fit).
    pub fn of(base: Address, size: usize) -> Option<Self> {
        let b = base.value();
        if size < DOS_HEADER_BYTES || load::<u16>(b) != DOS_SIGNATURE {
            return None;
        }
        let new_header = load::<i32>(b + DOS_NEW_HEADER) as u32 as usize;
        if new_header > size.wrapping_sub(NT_HEADERS_BYTES) {
            return None;
        }
        let nt = b + new_header;
        let directory_rva = load::<u32>(nt + NT_EXPORT_DIRECTORY) as usize;
        let directory_size = load::<u32>(nt + NT_EXPORT_DIRECTORY + 4) as usize;
        if directory_rva == 0
            || directory_size < EXPORT_DIRECTORY_BYTES
            || directory_rva > size.wrapping_sub(EXPORT_DIRECTORY_BYTES)
        {
            return None;
        }
        let e = b + directory_rva;
        let functions = load::<u32>(e + EXPORT_FUNCTIONS) as usize;
        let names = load::<u32>(e + EXPORT_NAMES) as usize;
        let ordinals = load::<u32>(e + EXPORT_ORDINALS) as usize;
        let function_count = load::<u32>(e + EXPORT_FUNCTION_COUNT);
        let name_count = load::<u32>(e + EXPORT_NAME_COUNT);
        if functions > size
            || names > size
            || ordinals > size
            || u64::from(function_count) * 4 > (size - functions) as u64
            || u64::from(name_count) * 4 > (size - names) as u64
        {
            return None;
        }
        Some(Self {
            base: b,
            size,
            functions: b + functions,
            names: b + names,
            ordinals: b + ordinals,
            name_count,
            function_count,
        })
    }

    /// NumberOfNames (C's `count`).
    #[inline]
    pub fn name_count(&self) -> u32 {
        self.name_count
    }

    /// NumberOfFunctions (C's `nfunctions`).
    #[inline]
    pub fn function_count(&self) -> u32 {
        self.function_count
    }

    /// The function-table entry name `i` leads to (`&functions[ordinals[i]]`); None where udv_find_entries refuses
    /// the table: `i` past the names, its name's RVA not below the image's size, or its ordinal not below
    /// NumberOfFunctions.
    pub fn named_entry(&self, i: u32) -> Option<ExportEntry> {
        if i >= self.name_count || self.name_rva(i) as usize >= self.size {
            return None;
        }
        let ordinal = load::<u16>(self.ordinals + 2 * i as usize);
        self.entry(u32::from(ordinal))
    }

    /// Name `i` is `name` (C's `!strcmp(base + names[i], name)`); false when `i` is past the names or its RVA is not
    /// below the image's size.
    pub fn name_is(&self, i: u32, name: &CStr) -> bool {
        if i >= self.name_count {
            return false;
        }
        let rva = self.name_rva(i) as usize;
        if rva >= self.size {
            return false;
        }
        // SAFETY: a 0-ended name inside the mapped image (the export table's own; C's strcmp reads it the same way).
        unsafe { CStr::from_ptr((self.base + rva) as *const c_char) == name }
    }

    /// Entry `index` of the function table (`&functions[index]`, ui_exports' slots); None past NumberOfFunctions.
    pub fn entry(&self, index: u32) -> Option<ExportEntry> {
        if index >= self.function_count {
            return None;
        }
        NonNull::new((self.functions + 4 * index as usize) as *mut u32).map(ExportEntry)
    }

    /// names[i] (i below the count).
    fn name_rva(&self, i: u32) -> u32 {
        load::<u32>(self.names + 4 * i as usize)
    }
}

/// One entry of an export table's function table: the RVA (of the running image) the loader hands out for that
/// export. Pointer-sized: `Option<ExportEntry>` is C's `uint32_t *` (null: not found).
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct ExportEntry(NonNull<u32>);

impl ExportEntry {
    /// The RVA the entry holds now (C's plain `*entry`).
    #[inline]
    pub fn get(self) -> u32 {
        load::<u32>(self.0.as_ptr() as usize)
    }

    /// ux_set_entry(entry, value): VirtualProtect(entry, 4, PAGE_READWRITE) [refused: false, nothing changed];
    /// InterlockedExchange of `value`; the old protection back (its answer ignored); true.
    pub fn set(self, value: u32) -> bool {
        let p = self.0.as_ptr();
        let mut old = 0u32;
        // SAFETY: Windows checks the range and answers failure.
        if unsafe { VirtualProtect(p.cast(), 4, os::PAGE_READWRITE, &mut old) } == 0 {
            return false;
        }
        // SAFETY: the entry is mapped (VirtualProtect accepted it) and now writable: C's interlocked exchange there.
        unsafe { core::sync::atomic::AtomicU32::from_ptr(p) }
            .swap(value, core::sync::atomic::Ordering::SeqCst);
        let mut ignored = 0u32;
        // SAFETY: the protection the entry had, back (C ignores the answer).
        unsafe { VirtualProtect(p.cast(), 4, old, &mut ignored) };
        true
    }

    /// An entry C hands over (the C module's entry pointer): c_api.rs and the core only.
    #[inline]
    pub fn from_c(entry: *mut u32) -> Option<Self> {
        NonNull::new(entry).map(Self)
    }

    /// The entry as C sees it (`uint32_t *`): c_api.rs and the core only.
    #[inline]
    pub const fn as_c(self) -> *mut u32 {
        self.0.as_ptr()
    }
}

// SAFETY: ExportEntry is a transparent non-null pointer, so Option<ExportEntry> is C's nullable `uint32_t *`.
unsafe impl crate::c::SameLayout<*mut u32> for Option<ExportEntry> {}

/// A plain load from the image's headers or tables (C's plain field read; any alignment).
#[inline]
fn load<T: crate::mem::Plain>(at: usize) -> T {
    Address::new(at).load_plain()
}
