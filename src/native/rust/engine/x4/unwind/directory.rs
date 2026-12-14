//! Two directory searches. The image reader probes a record at a time, the hot walk uses plain loads.
use core::mem::size_of;
use core::ptr;

use ::x4::c::put;

use super::{c_api, x4_needs};

/// One Win64 runtime function. All three offsets are relative to the image.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Function {
    /// First instruction.
    pub begin: u32,
    /// First byte beyond this fragment.
    pub end: u32,
    /// Offset of the unwind information.
    pub data: u32,
}

impl Function {
    /// Decode one record, including a possibly unaligned chained parent.
    pub fn decode(bytes: &[u8]) -> Option<Self> {
        Some(Self {
            begin: u32::from_le_bytes(bytes.get(..4)?.try_into().ok()?),
            end: u32::from_le_bytes(bytes.get(4..8)?.try_into().ok()?),
            data: u32::from_le_bytes(bytes.get(8..12)?.try_into().ok()?),
        })
    }

    /// Read a whole record in a single guarded operation.
    pub fn read(at: usize) -> Option<Self> {
        let mut bytes = [0; size_of::<Self>()];
        c_api::read(at, &mut bytes)?;
        Self::decode(&bytes)
    }
}

/// The starting RVA for the current build or the synthetic image.
pub fn address() -> u32 {
    if x4_needs::use_build() { c_api::build_rva() } else { c_api::pdata_rva() }
}

/// Byte count selected independently so header probes retain their read order.
pub fn size() -> u32 {
    if x4_needs::use_build() { c_api::build_size() } else { c_api::pdata_size() }
}

/// Check the PE headers before publishing the count. An absent DOS signature permits a mapped copy.
pub fn table(base: *const u8, count: *mut u32) -> *const Function {
    if base.is_null() || c_api::headers_match(base) == 0 {
        return ptr::null();
    }
    put(count, size() / size_of::<Function>() as u32);
    base.wrapping_add(address() as usize).cast()
}

/// Return one for a real directory, zero on refusal and minus one for a synthetic frameless region.
pub fn presence(base: *const u8) -> i32 {
    let mut count = 0;
    let records = table(base, &mut count);
    if records.is_null() {
        return 0;
    }
    if c_api::has_dos(base) != 0 {
        return 1;
    }
    let end = records.wrapping_add(count as usize).wrapping_sub(1);
    if let Some(first) = Function::read(records as usize)
        && let Some(last) = Function::read(end as usize)
        && x4_needs::plausible(first, last)
    {
        return 1;
    }
    -1
}

/// Return the address of the matching fragment. A failed guarded probe aborts the search.
pub fn function(base: *const u8, rva: u32) -> Option<*const Function> {
    let mut hi = 0;
    let records = table(base, &mut hi);
    if records.is_null() {
        return None;
    }
    let mut lo = 0;
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        let at = records.wrapping_add(mid as usize);
        let f = Function::read(at as usize)?;
        if rva < f.begin {
            hi = mid;
        } else if rva >= f.end {
            lo = mid + 1;
        } else {
            return Some(at);
        }
    }
    None
}

/// Find the first end greater than the RVA and test its begin only once.
pub fn find(records: *const Function, count: u32, rva: u32) -> *const Function {
    let (mut lo, mut hi) = (0, count);
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        if c_api::end_at(records, mid) <= rva {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if lo < count && c_api::begin_at(records, lo) <= rva {
        records.wrapping_add(lo as usize)
    } else {
        ptr::null()
    }
}

/// Use the ready cache only for the image it was built for. Windows handles every miss.
pub fn lookup(pc: u64, base: *mut u64) -> *mut Function {
    let mut state = c_api::image_state();
    if state == 0 {
        c_api::prepare_image();
        state = c_api::image_state();
    }
    if state == 1
        && pc.wrapping_sub(c_api::cache_base()) < c_api::cache_span()
        && c_api::cache_base() == c_api::image() as u64
    {
        let rva = pc.wrapping_sub(c_api::cache_base()) as u32;
        let found = find(c_api::cache_table(), c_api::cache_count(), rva);
        if !found.is_null() {
            put(base, c_api::cache_base());
            return found.cast_mut();
        }
    }
    c_api::windows_lookup(pc, base)
}
