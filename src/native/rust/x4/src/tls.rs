//! Per-thread values: our own thread-locals (C's `_Thread_local`), and X4's per-thread block (its random word).
use core::ffi::c_void;
use core::sync::atomic::{AtomicU32, Ordering};

use crate::address::Address;
use crate::generated::{teb, thread_state};
use crate::mem::Plain;

unsafe extern "system" {
    fn TlsAlloc() -> u32;
    fn TlsGetValue(index: u32) -> *mut c_void;
    fn TlsSetValue(index: u32, value: *mut c_void) -> i32;
}

/// TLS_OUT_OF_INDEXES.
const NO_INDEX: u32 = u32::MAX;

/// A value of up to 8 bytes per thread, every thread starting at `initial` (C's `static _Thread_local T x = v;`).
/// Kept in one Windows TLS slot, allocated at first use; a thread that never set it reads `initial`.
pub struct ThreadLocal<T: Plain> {
    index: AtomicU32,
    initial: u64,
    kind: core::marker::PhantomData<T>,
}

// SAFETY: each thread reads and writes only its own slot value; the slot index is set once, atomically.
unsafe impl<T: Plain> Sync for ThreadLocal<T> {}

impl<T: Plain> ThreadLocal<T> {
    /// A thread-local whose every thread starts at `initial`.
    pub const fn new(initial: T) -> Self {
        const {
            assert!(size_of::<T>() <= 8, "x4::ThreadLocal holds at most 8 bytes; larger values: ask the lead")
        };
        Self { index: AtomicU32::new(NO_INDEX), initial: to_bits(initial), kind: core::marker::PhantomData }
    }

    fn slot(&self) -> u32 {
        let index = self.index.load(Ordering::Acquire);
        if index != NO_INDEX {
            return index;
        }
        // SAFETY: TlsAlloc has no preconditions.
        let fresh = unsafe { TlsAlloc() };
        assert!(fresh != NO_INDEX, "out of Windows TLS slots");
        match self.index.compare_exchange(NO_INDEX, fresh, Ordering::AcqRel, Ordering::Acquire) {
            Ok(_) => fresh,
            Err(won) => won, // another thread allocated first; ours stays unused (a slot is never freed)
        }
    }

    /// This thread's value.
    #[inline]
    pub fn get(&self) -> T {
        // SAFETY: the slot was allocated by `slot`; an unset slot reads 0, which maps to `initial`.
        let raw = unsafe { TlsGetValue(self.slot()) } as u64;
        from_bits(raw ^ self.initial)
    }

    /// Set this thread's value.
    #[inline]
    pub fn set(&self, value: T) {
        // SAFETY: as get; stored XOR initial so an unset slot (0) reads as `initial`.
        unsafe { TlsSetValue(self.slot(), (to_bits(value) ^ self.initial) as usize as *mut c_void) };
    }
}

/// A value's bytes as a u64 (zero-extended).
const fn to_bits<T: Plain>(value: T) -> u64 {
    let mut bytes = [0u8; 8];
    // SAFETY: T is plain and at most 8 bytes (checked in new); its bytes are copied into the low bytes.
    unsafe {
        core::ptr::copy_nonoverlapping((&raw const value).cast::<u8>(), bytes.as_mut_ptr(), size_of::<T>())
    };
    u64::from_le_bytes(bytes)
}

/// A u64's low bytes as a T.
fn from_bits<T: Plain>(bits: u64) -> T {
    let bytes = bits.to_le_bytes();
    // SAFETY: T is plain (any bytes are valid) and at most 8 bytes.
    unsafe { core::ptr::read_unaligned(bytes.as_ptr().cast::<T>()) }
}

/// This thread's TEB.
#[inline(always)]
fn teb() -> Address {
    let teb: usize;
    // SAFETY: gs:[0x30] is the TEB's self pointer on x64 Windows.
    unsafe {
        core::arch::asm!("mov {}, gs:[0x30]", out(reg) teb, options(nostack, readonly, preserves_flags))
    };
    Address::new(teb)
}

/// X4's per-thread block on this thread (TLS slot 0 of the TEB's slot array); NULL when the thread has none. Plain
/// loads of this thread's own structures, as the C reads them.
pub fn x4_block() -> Address {
    let slots_at = teb().offset(teb::proposed::THREAD_LOCAL_STORAGE_POINTER);
    // SAFETY: this thread's TEB is mapped while the thread runs; its slot-array pointer is a plain word.
    let slots = unsafe { slots_at.as_c().cast::<usize>().read_volatile() };
    if slots == 0 {
        return Address::NULL;
    }
    // SAFETY: the slot array of this thread (allocated by the loader when the thread started); slot 0 is a word.
    Address::new(unsafe { (slots as *const usize).read_volatile() })
}

/// The address of this thread's X4 random word (the state Random::U64State steps); NULL when there is none.
pub fn random_word_address() -> Address {
    let block = x4_block();
    if block.is_null() { Address::NULL } else { block.offset(thread_state::RNG_STATE) }
}

/// This thread's X4 random word (a plain load, as X4 reads it); None when there is none.
pub fn random_word() -> Option<u64> {
    let at = random_word_address();
    if at.is_null() {
        return None;
    }
    // SAFETY: this thread's own X4 TLS block, live while the thread runs.
    Some(unsafe { at.as_c().cast::<u64>().read_volatile() })
}

/// Set this thread's X4 random word, as X4's own code stores it (a plain store); false when there is none.
pub fn set_random_word(value: u64) -> bool {
    let at = random_word_address();
    if at.is_null() {
        return false;
    }
    // SAFETY: this thread's own X4 TLS block, live while the thread runs; X4 itself stores this word in place.
    unsafe { at.as_c().cast::<u64>().write_volatile(value) };
    true
}

/// The TEB's TLS slot array of this thread, by a plain load (as C's `*(void ***)(NtCurrentTeb() + 0x58)`); a module
/// then reads slot 0 guarded (`Address::read`) or plainly (`x4_block`) exactly as its C does.
pub fn slot_array() -> Address {
    let slots_at = teb().offset(teb::proposed::THREAD_LOCAL_STORAGE_POINTER);
    // SAFETY: this thread's TEB is mapped while the thread runs; the slot-array pointer is a plain word.
    Address::new(unsafe { slots_at.as_c().cast::<usize>().read_volatile() })
}

/// A plain load of a value inside X4's per-thread block of this thread (C's `*(T *)(block + offset)`); None when
/// the thread has no block.
pub fn block_load<T: Plain>(offset: usize) -> Option<T> {
    let block = x4_block();
    if block.is_null() {
        return None;
    }
    // SAFETY: this thread's own X4 TLS block, live while the thread runs; any bytes are a valid T (Plain).
    Some(unsafe { block.offset(offset).as_c().cast::<T>().read_volatile() })
}
