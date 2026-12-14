//! Our pages within rel32 reach of X4's code: a data page whose words rewritten instructions read (`OwnPage`,
//! `Word`), and a page holding one jump to our code (`Stub`). Found by probing outward from an X4 fact in 64 KiB
//! steps, as the C modules do; never freed once in use (a thread may still run a stub or read a word).
use core::ffi::c_void;
use core::ptr::NonNull;

use crate::address::Address;
use crate::facts;
use crate::hook::Code;
use crate::image;
use crate::os::{self, FlushInstructionCache, GetCurrentProcess, VirtualAlloc, VirtualFree};

/// `jmp [rip+0]` and the 8-byte target after it.
const JUMP_STUB_BYTES: usize = 14;
/// How far from the anchor a page is searched (every candidate stays within rel32 of the image).
const SEARCH_SPAN: usize = 0x7000_0000;
/// The search's step and the anchor's rounding (the allocation granularity).
const SEARCH_STEP: usize = 0x1_0000;

/// An X4 fact a page is searched near: its 9.00 RVA (a function, a site, a global).
pub trait Anchor {
    /// The 9.00 RVA the search starts from.
    fn rva(&self) -> u32;
}

impl Anchor for facts::Function {
    fn rva(&self) -> u32 {
        self.rva
    }
}

impl Anchor for facts::Site {
    fn rva(&self) -> u32 {
        self.rva
    }
}

impl Anchor for facts::Global {
    fn rva(&self) -> u32 {
        self.rva
    }
}

impl<T: Anchor + ?Sized> Anchor for &T {
    fn rva(&self) -> u32 {
        (**self).rva()
    }
}

mod sealed {
    pub trait Sealed {}
}

/// What a site's displacement can point at: our code or a word of ours (`Site::reaches`). Sealed.
pub trait Reach: sealed::Sealed {
    #[doc(hidden)]
    fn address(self) -> *const u8;
}

impl sealed::Sealed for Code {}
impl Reach for Code {
    fn address(self) -> *const u8 {
        self.as_bytes()
    }
}

impl sealed::Sealed for Word {}
impl Reach for Word {
    fn address(self) -> *const u8 {
        self.as_bytes()
    }
}

/// An 8-byte word of our own page that X4's rewritten instruction reads: the pointer a rewritten load loads,
/// the code a rewritten `call [rip+d32]` calls. X4 reads it at any time, so every store is one aligned store.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Word(NonNull<u64>);

impl Word {
    /// The word at `at` of a page or region of ours (its caller checked alignment and bounds).
    #[inline]
    pub(super) fn at(at: NonNull<u64>) -> Word {
        Word(at)
    }

    /// Store our code's address (what a rewritten call-through calls).
    #[inline]
    pub fn store_code(self, code: Code) {
        // SAFETY: an 8-aligned word inside our own read-write page (OwnPage::word checked the offset); volatile:
        // X4 reads it concurrently, so the store is one `mov`, never merged or dropped.
        unsafe { self.0.as_ptr().write_volatile(code.as_c() as u64) }
    }

    /// The word holds this code's address.
    #[inline]
    pub fn holds_code(self, code: Code) -> bool {
        // SAFETY: as store_code, a load.
        unsafe { self.0.as_ptr().read_volatile() == code.as_c() as u64 }
    }

    /// Store an address of X4's (what a rewritten load loads: X4's own global, or a stand-in of ours).
    #[inline]
    pub fn store_address(self, address: Address) {
        // SAFETY: as store_code.
        unsafe { self.0.as_ptr().write_volatile(address.value() as u64) }
    }

    /// The address the word holds now.
    #[inline]
    pub fn address(self) -> Address {
        // SAFETY: as store_code, a load.
        Address::new(unsafe { self.0.as_ptr().read_volatile() } as usize)
    }

    /// The word's value (a plain volatile load: C's `*(volatile LONG64 *)p`, e.g. a stub's counter).
    #[inline]
    pub fn get(self) -> u64 {
        // SAFETY: as store_code, a load.
        unsafe { self.0.as_ptr().read_volatile() }
    }

    /// Set the word's value (a plain volatile store: C's `*(volatile LONG64 *)p = v`).
    #[inline]
    pub fn set(self, value: u64) {
        // SAFETY: as store_code.
        unsafe { self.0.as_ptr().write_volatile(value) }
    }

    /// The address as C sees it: c_api.rs and the core only.
    #[inline]
    pub const fn as_c(self) -> *mut u64 {
        self.0.as_ptr()
    }

    pub(super) const fn as_bytes(self) -> *const u8 {
        self.0.as_ptr().cast_const().cast()
    }
}

/// A read-write page of ours, `SIZE` bytes, within rel32 reach of X4's code. Pointer-sized: `Option<OwnPage<N>>` is
/// C's `unsigned char *` (null: not found yet), so a module's state keeps it where C kept its page pointer.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct OwnPage<const SIZE: usize>(NonNull<u8>);

impl<const SIZE: usize> OwnPage<SIZE> {
    /// The nearest free page around `anchor` that `accept` takes (it checks that every site reaches its word);
    /// a refused page is released and the search goes on. Nearer first, below before above. None when none.
    pub fn near(anchor: impl Anchor, mut accept: impl FnMut(Self) -> bool) -> Option<Self> {
        const { assert!(SIZE > 0) };
        let page = alloc_near(image::p(anchor.rva()), SIZE, |candidate| {
            NonNull::new(candidate).is_some_and(|start| accept(Self(start)))
        });
        NonNull::new(page).map(Self)
    }

    /// The word at `OFFSET`: inside the page and 8-aligned, or the module does not compile.
    #[inline]
    pub fn word<const OFFSET: usize>(self) -> Word {
        const {
            assert!(
                OFFSET.is_multiple_of(8) && OFFSET + 8 <= SIZE,
                "a word must be 8-aligned and inside the page"
            )
        };
        // SAFETY: OFFSET is inside the page (checked at compile time), so the pointer is non-null and in bounds.
        Word(unsafe { NonNull::new_unchecked(self.0.as_ptr().add(OFFSET).cast()) })
    }

    /// The address of the byte at `OFFSET` (inside the page, or the module does not compile): a record of ours on
    /// the page that a word points X4 at (`Word::store_address`).
    #[inline]
    pub fn address_at<const OFFSET: usize>(self) -> Address {
        const { assert!(OFFSET < SIZE, "the offset must lie inside the page") };
        Address::new(self.0.as_ptr() as usize + OFFSET)
    }

    /// Zero `LENGTH` bytes from `OFFSET` (checked at compile time to lie inside the page).
    #[inline]
    pub fn zero<const OFFSET: usize, const LENGTH: usize>(self) {
        const { assert!(OFFSET + LENGTH <= SIZE, "the range must lie inside the page") };
        // SAFETY: our own read-write page; the range is inside it (checked at compile time).
        unsafe { core::ptr::write_bytes(self.0.as_ptr().add(OFFSET), 0, LENGTH) }
    }

    /// A page C hands over (a C test's stand-in, the C module's page pointer): c_api.rs and the core only.
    #[inline]
    pub fn from_c(page: *mut u8) -> Option<Self> {
        NonNull::new(page).map(Self)
    }

    /// The page as C sees it (`unsigned char *`): c_api.rs and the core only.
    #[inline]
    pub const fn as_c(self) -> *mut u8 {
        self.0.as_ptr()
    }
}

// SAFETY: OwnPage is a transparent non-null pointer, so Option<OwnPage> is C's nullable `unsigned char *`; C stores
// our page or a test's stand-in of the same size there, as it did in the C module.
unsafe impl<const SIZE: usize> crate::c::SameLayout<*mut u8> for Option<OwnPage<SIZE>> {}

/// A page of ours, `SIZE` bytes, within rel32 reach of X4's code, holding one `jmp [rip+0]` to our code and
/// executable (read-only). Pointer-sized like `OwnPage`.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Stub<const SIZE: usize>(NonNull<u8>);

impl<const SIZE: usize> Stub<SIZE> {
    /// The nearest free page around `anchor` whose start `reaches` takes (the site that will call it reaches it);
    /// the jump to `target` is written there and the page made executable. A refused page, or one whose
    /// protection cannot change, is released and the search goes on. None when none.
    pub fn near(anchor: impl Anchor, target: Code, mut reaches: impl FnMut(Code) -> bool) -> Option<Self> {
        const { assert!(SIZE >= JUMP_STUB_BYTES, "a stub page holds at least the jump") };
        let page = alloc_near(image::p(anchor.rva()), SIZE, |candidate| {
            NonNull::new(candidate).is_some_and(|start| reaches(Code::at(start.cast())))
                && make_jump_stub(candidate, SIZE, target.as_c())
        });
        NonNull::new(page).map(Self)
    }

    /// Where the stub starts: what the site calls.
    #[inline]
    pub fn code(self) -> Code {
        Code::at(self.0.cast())
    }

    /// A stub page C hands over (the C module's stub pointer): c_api.rs and the core only.
    #[inline]
    pub fn from_c(page: *mut u8) -> Option<Self> {
        NonNull::new(page).map(Self)
    }

    /// The page as C sees it (`unsigned char *`): c_api.rs and the core only.
    #[inline]
    pub const fn as_c(self) -> *mut u8 {
        self.0.as_ptr()
    }
}

// SAFETY: as OwnPage's: Option<Stub> is C's nullable `unsigned char *` of the stub page.
unsafe impl<const SIZE: usize> crate::c::SameLayout<*mut u8> for Option<Stub<SIZE>> {}

// ---- The search and the stub (the pilot's functions; view_points' sites.rs calls them until it uses the types) ----

/// The rel32 an instruction of `length` bytes at a 9.00 RVA needs to reach `target`.
#[inline]
pub fn disp_to(rva: u32, length: u32, target: *const u8) -> i32 {
    (target as isize).wrapping_sub(image::p(rva).wrapping_add(length as usize) as isize) as i32
}

/// The target is within a rel32 of that instruction.
#[inline]
pub fn disp_fits(rva: u32, length: u32, target: *const u8) -> bool {
    let d =
        (target as isize as i64).wrapping_sub(image::p(rva).wrapping_add(length as usize) as isize as i64);
    d >= i64::from(i32::MIN) && d <= i64::from(i32::MAX)
}

/// A page of our own near the image (read-write), found by probing outward from `anchor` in 64 KiB steps up to
/// 0x70000000 away, nearer first, below before above; `accept` decides (and may fill it); a refused page is
/// released and the search goes on. Null when none.
pub fn alloc_near(anchor: *const u8, size: usize, accept: impl FnMut(*mut u8) -> bool) -> *mut u8 {
    alloc_near_within(anchor, size, SEARCH_SPAN, accept)
}

/// `alloc_near` whose probes stop before `span` (cover_slots' and pilot_travel's searches end at 0x60000000).
pub fn alloc_near_within(
    anchor: *const u8,
    size: usize,
    span: usize,
    mut accept: impl FnMut(*mut u8) -> bool,
) -> *mut u8 {
    let at = (anchor as usize) & !(SEARCH_STEP - 1);
    let mut distance = SEARCH_STEP;
    while distance < span {
        for below in [true, false] {
            let candidate = if below { at.wrapping_sub(distance) } else { at.wrapping_add(distance) };
            // SAFETY: VirtualAlloc at a hint either maps fresh memory or fails.
            let p = unsafe {
                VirtualAlloc(
                    candidate as *mut c_void,
                    size,
                    os::MEM_RESERVE | os::MEM_COMMIT,
                    os::PAGE_READWRITE,
                )
            }
            .cast::<u8>();
            if p.is_null() {
                continue;
            }
            if accept(p) {
                return p;
            }
            // SAFETY: p is the allocation just made, not handed to anyone.
            unsafe { VirtualFree(p.cast(), 0, os::MEM_RELEASE) };
        }
        distance += SEARCH_STEP;
    }
    core::ptr::null_mut()
}

/// Fill a fresh page with `jmp [rip+0]; dq target` and make it executable (read-only) through the gate's
/// code_protect, as every protection change of the C unit; false when the protection change fails. `page` is a
/// page `alloc_near` just returned (not yet shared with anything), `size` its size.
pub fn make_jump_stub(page: *mut u8, size: usize, target: *const c_void) -> bool {
    const JUMP: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
    if size < JUMP_STUB_BYTES {
        return false;
    }
    // SAFETY: page is our fresh read-write allocation of `size` >= 14 bytes.
    unsafe {
        core::ptr::copy_nonoverlapping(JUMP.as_ptr(), page, JUMP.len());
        page.add(JUMP.len()).cast::<*const c_void>().write_unaligned(target);
    }
    let mut old = 0u32;
    // SAFETY: the C wrapper checks the range and reports failure; the page is ours.
    if unsafe { super::x4c_code_protect(page, size, os::PAGE_EXECUTE_READ, &mut old) } == 0 {
        return false;
    }
    // SAFETY: flushing our own page.
    unsafe { FlushInstructionCache(GetCurrentProcess(), page.cast_const().cast(), size) };
    true
}
