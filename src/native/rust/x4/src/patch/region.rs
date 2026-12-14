//! A region of our code whose size is known only at run time: ui_guard's near region (0x100 + count * 0x40 bytes
//! rounded to 4 KiB, the count the tests swap; its search anchored at the image stand-in the tests redirect) and
//! userdata's page of export stubs ABOVE the image (an export table entry holds a 32-bit RVA, so the page must lie
//! within 4 GiB above the image's start). Both are written in C's plain session: VirtualProtect read-write, the
//! whole region filled, the bytes written, VirtualProtect execute-read, FlushInstructionCache. Never freed once in
//! use (a thread may still run its code).
//!
//! The region's size is the allocation's own (its committed bytes, asked of Windows), so no length a module keeps
//! can reach past it: the size the module asked for, rounded up to whole pages (C's sizes are whole pages).
use core::ffi::c_void;
use core::ptr::NonNull;

use super::code::{ABSOLUTE_JUMP, absolute_jump};
use crate::address::Address;
use crate::hook::Code;
use crate::image;
use crate::os::{self, FlushInstructionCache, GetCurrentProcess, VirtualAlloc};

/// The step of the search above the image and the rounding of its start (the allocation granularity).
const ABOVE_STEP: usize = 0x1_0000;
/// A page above the image must end before this distance from the image's start (C's `at + size - base <
/// 0xffff0000`): every byte of it has a 32-bit RVA.
const ABOVE_LIMIT: usize = 0xffff_0000;
/// `int3`.
const INT3: u8 = 0xcc;

/// A region of our code, its size known only at run time. Pointer-sized: `Option<CodeRegion>` is C's `unsigned char
/// *` (null: no region yet), so a module's state keeps it where the C kept its region pointer.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct CodeRegion(NonNull<u8>);

impl CodeRegion {
    /// ui_guard's search (uiguard_alloc): from `base` + the running build's RVA of `rva900` (C's `X4B(pnat_base,
    /// rva)`) rounded down to 64 KiB, `size` bytes reserved and committed read-write at 64 KiB steps, below before
    /// above, nearer first, while the distance is below `span`; `accept` decides (the module's reach test over its
    /// lowest and highest entry); a refused region is released and the search goes on. None when none.
    pub fn near_in(
        base: Address,
        rva900: u32,
        size: usize,
        span: usize,
        mut accept: impl FnMut(Self) -> bool,
    ) -> Option<Self> {
        let anchor = image::b(base.as_c().cast_const(), rva900);
        let region = super::page::alloc_near_within(anchor, size, span, |candidate| {
            NonNull::new(candidate).is_some_and(|start| accept(Self(start)))
        });
        NonNull::new(region).map(Self)
    }

    /// userdata's search (udv_alloc_page): the first address from the image's end (`base` + `image_size`, rounded
    /// up to 64 KiB) on, in 64 KiB steps, where `size` bytes can be reserved and committed read-write, while the
    /// region ends below 0xffff0000 bytes from `base` (a 32-bit RVA reaches all of it). None when none.
    pub fn above(base: Address, image_size: usize, size: usize) -> Option<Self> {
        let start = base.value().wrapping_add(image_size).wrapping_add(ABOVE_STEP - 1) & !(ABOVE_STEP - 1);
        let mut at = start;
        while at.wrapping_add(size).wrapping_sub(base.value()) < ABOVE_LIMIT {
            // SAFETY: VirtualAlloc at a hint either maps fresh memory or fails.
            let p = unsafe {
                VirtualAlloc(at as *mut c_void, size, os::MEM_RESERVE | os::MEM_COMMIT, os::PAGE_READWRITE)
            };
            if let Some(region) = NonNull::new(p.cast::<u8>()) {
                return Some(Self(region));
            }
            at = at.wrapping_add(ABOVE_STEP);
        }
        None
    }

    /// The region's size: its allocation's committed bytes (what the module asked for, in whole pages), whatever
    /// each page's protection.
    #[inline]
    pub fn size(self) -> usize {
        os::allocation_bytes(self.start())
    }

    /// Where the region starts.
    #[inline]
    pub fn start(self) -> Address {
        Address::new(self.0.as_ptr() as usize)
    }

    /// One write session as the C makes it: VirtualProtect(region, size, PAGE_READWRITE) [refused: false, nothing
    /// written]; every byte set to `fill`; `body`; VirtualProtect(region, size, PAGE_EXECUTE_READ) EVEN when `body`
    /// refused; false when either refused (no flush); FlushInstructionCache(region, size); true.
    pub fn write(self, fill: u8, body: impl FnOnce(&mut RegionWriter) -> bool) -> bool {
        let size = self.size();
        let p = self.0.as_ptr();
        let at = Address::new(p as usize);
        // C's VirtualProtect = the gate's code_protect in the gate's unit (x4/code_protect.h's macro).
        if super::protect_code(at, size, os::PAGE_READWRITE).is_none() {
            return false;
        }
        // SAFETY: the whole region is ours and now writable (the protection change above covered it).
        unsafe { core::ptr::write_bytes(p, fill, size) };
        let ok = body(&mut RegionWriter { start: self.0, size });
        if super::protect_code(at, size, os::PAGE_EXECUTE_READ).is_none() || !ok {
            return false;
        }
        // SAFETY: flushing our own region.
        unsafe { FlushInstructionCache(GetCurrentProcess(), p.cast_const().cast(), size) };
        true
    }

    /// The address of the byte at `offset` (a stub's start, what an entry's jump targets); None past the region.
    #[inline]
    pub fn address_at(self, offset: usize) -> Option<Address> {
        (offset < self.size()).then(|| Address::new(self.0.as_ptr() as usize + offset))
    }

    /// The region holds `bytes` at `offset` (C's plain memcmp); false past the region.
    pub fn holds(self, offset: usize, bytes: &[u8]) -> bool {
        if offset.checked_add(bytes.len()).is_none_or(|end| end > self.size()) {
            return false;
        }
        // SAFETY: the range lies inside our committed region (checked above), which is always readable.
        let here =
            unsafe { core::slice::from_raw_parts(self.0.as_ptr().add(offset).cast_const(), bytes.len()) };
        here == bytes
    }

    /// texture_find's session over the region's first `bytes` only (its code page; the pages after it stay
    /// read-write data): code_protect(start, bytes, PAGE_READWRITE) [refused: false, nothing written]; the first
    /// `filled` bytes set to `fill`; `body` (writes inside the first `bytes`); code_protect(start, bytes,
    /// PAGE_EXECUTE_READ) [refused: false]; false when `body` refused; FlushInstructionCache(start, filled); true.
    pub fn write_first(
        self,
        bytes: usize,
        filled: usize,
        fill: u8,
        body: impl FnOnce(&mut RegionWriter) -> bool,
    ) -> bool {
        let size = bytes.min(self.size());
        let at = self.start();
        if super::protect_code(at, size, os::PAGE_READWRITE).is_none() {
            return false;
        }
        // SAFETY: the first `size` bytes are ours and now writable (the protection change above covered them).
        unsafe { core::ptr::write_bytes(self.0.as_ptr(), fill, filled.min(size)) };
        let ok = body(&mut RegionWriter { start: self.0, size });
        if super::protect_code(at, size, os::PAGE_EXECUTE_READ).is_none() || !ok {
            return false;
        }
        super::flush_code(at, filled.min(size));
        true
    }

    /// The 8-aligned word at `offset` of a data part of the region (a counter a stub increments, a way back a stub
    /// jumps through); None when unaligned or past the region. Never on a part `write_first` made code.
    pub fn word(self, offset: usize) -> Option<super::Word> {
        let inside = offset.is_multiple_of(8) && offset.checked_add(8).is_some_and(|end| end <= self.size());
        // SAFETY: inside the region (checked), so the pointer is non-null and in bounds.
        inside.then(|| super::Word::at(unsafe { NonNull::new_unchecked(self.0.as_ptr().add(offset).cast()) }))
    }

    /// Set `length` bytes from `offset` of a data part of the region to `byte` (C's memset of the page's data);
    /// false (nothing set) past the region. Never on a part `write_first` made code.
    pub fn fill(self, offset: usize, length: usize, byte: u8) -> bool {
        if offset.checked_add(length).is_none_or(|end| end > self.size()) {
            return false;
        }
        // SAFETY: inside our region (checked), in its read-write data part (the caller's rule above).
        unsafe { core::ptr::write_bytes(self.0.as_ptr().add(offset), byte, length) };
        true
    }

    /// The region holds `jmp [rip+0]; dq target` at `offset` (C's 14-byte compare with pview_abs_jump's bytes).
    #[inline]
    pub fn holds_jump(self, offset: usize, target: Code) -> bool {
        self.holds(offset, &absolute_jump(target.as_c() as usize))
    }

    /// A region C hands over (the C module's region pointer, a test's stand-in): c_api.rs and the core only.
    #[inline]
    pub fn from_c(region: *mut u8) -> Option<Self> {
        NonNull::new(region).map(Self)
    }

    /// The region as C sees it (`unsigned char *`): c_api.rs and the core only.
    #[inline]
    pub const fn as_c(self) -> *mut u8 {
        self.0.as_ptr()
    }
}

// SAFETY: CodeRegion is a transparent non-null pointer, so Option<CodeRegion> is C's nullable `unsigned char *`.
unsafe impl crate::c::SameLayout<*mut u8> for Option<CodeRegion> {}

/// The writes of one session at offsets of the region, each checked against the region's size (refused, false,
/// nothing written, where C would write past it; no C caller does).
pub struct RegionWriter {
    start: NonNull<u8>,
    size: usize,
}

impl RegionWriter {
    /// The region's bytes `offset .. offset + length`, or None past the region.
    fn room(&mut self, offset: usize, length: usize) -> Option<&mut [u8]> {
        let end = offset.checked_add(length)?;
        if end > self.size {
            return None;
        }
        // SAFETY: the range lies inside our region, made read-write by the session this writer belongs to; the
        // writer is borrowed mutably, so this is the session's only view of the region.
        Some(unsafe { core::slice::from_raw_parts_mut(self.start.as_ptr().add(offset), length) })
    }

    /// The region's size (as the session protected it).
    #[inline]
    pub fn size(&self) -> usize {
        self.size
    }

    /// The address of the byte at `offset` (where a moved displacement is measured from); None past the region.
    #[inline]
    pub fn address_at(&self, offset: usize) -> Option<Address> {
        (offset < self.size).then(|| Address::new(self.start.as_ptr() as usize + offset))
    }

    /// `int3` over `length` bytes from `offset` (C's memset 0xcc).
    pub fn fill_int3(&mut self, offset: usize, length: usize) -> bool {
        self.room(offset, length).map(|room| room.fill(INT3)).is_some()
    }

    /// `bytes` at `offset` (C's memcpy: a routine's bytes, a trampoline composed by the module, a stub).
    pub fn copy(&mut self, offset: usize, bytes: &[u8]) -> bool {
        self.room(offset, bytes.len()).map(|room| room.copy_from_slice(bytes)).is_some()
    }

    /// `jmp [rip+0]; dq code` at `offset` (C's pview_abs_jump to our code; udv_arm's export stubs).
    pub fn jump(&mut self, offset: usize, code: Code) -> bool {
        self.copy(offset, &absolute_jump(code.as_c() as usize))
    }

    /// `jmp [rip+0]; dq to` at `offset` (C's pview_abs_jump back into X4's code).
    pub fn jump_back(&mut self, offset: usize, to: Address) -> bool {
        self.copy(offset, &absolute_jump(to.value()))
    }

    /// A trampoline at `offset`: `stolen` bytes, then the jump back to `resume` (C's memcpy + pview_abs_jump).
    /// Checked whole before anything is written.
    pub fn trampoline(&mut self, offset: usize, stolen: &[u8], resume: Address) -> bool {
        let Some(room) = self.room(offset, stolen.len() + ABSOLUTE_JUMP) else {
            return false;
        };
        room[..stolen.len()].copy_from_slice(stolen);
        room[stolen.len()..].copy_from_slice(&absolute_jump(resume.value()));
        true
    }
}
