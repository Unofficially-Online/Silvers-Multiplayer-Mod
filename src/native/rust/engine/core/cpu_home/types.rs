//! The module's numbers, the cache and core records the tests build, the shared list's layout and the
//! kernel32 calls looked up at arming (C's core/cpu_home/types.h).
use core::ffi::c_int;
use x4::thread::Handle;

/// L3 caches read at most.
pub const CACHES: usize = 16;
/// X4 processes the shared list holds.
pub const PIDS: usize = 8;
/// Cores the large cache needs at least.
pub const MIN_CORES: u32 = 6;
/// Fast cores a core of its own needs at least.
pub const OWN_MIN_CORES: u32 = 8;
/// Milliseconds between two looks.
pub const POLL_MS: u64 = 2000;
/// An X4 this much slower (percent of the owner's step) counts as the slower one.
pub const SLOWER_PCT: i64 = 115;
/// Looks in a row as the slower one before it takes the large cache over.
pub const SLOWER_LOOKS: u32 = 5;
/// Milliseconds the owner keeps the large cache at least.
pub const HOLD_MS: u32 = 30000;
/// Logical processors this module handles (one processor group).
pub const PROCESSORS: usize = 64;
/// The bytes of the system CPU set information buffer.
pub const SETS_BYTES: usize = 65536;
/// The largest processor information read (C's 1 << 20).
pub const INFO_MAX: u32 = 1 << 20;

/// An L3 cache: its logical processors and its size (C's chome_cache).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Cache {
    /// Its logical processors.
    pub mask: u64,
    /// Its bytes.
    pub bytes: u32,
}

/// A core: its logical processors and Windows' efficiency class (C's chome_core).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Core {
    /// Its logical processors.
    pub mask: u64,
    /// Windows' efficiency class (higher: faster).
    pub speed: u32,
}

/// The shared list (C's chome_shared: pid[8], busy[8], owner, changed; volatile LONGs): byte offsets.
pub mod shared {
    /// The list's bytes.
    pub const BYTES: usize = 72;
    /// pid[0]: the X4 processes of the list (0 free).
    pub const PID: usize = 0;
    /// busy[0]: each one's step, microseconds.
    pub const BUSY: usize = 32;
    /// The large cache's owner.
    pub const OWNER: usize = 64;
    /// When the owner changed (GetTickCount).
    pub const CHANGED: usize = 68;
}

/// GetSystemCpuSetInformation (C's chome_info_fn).
pub type InfoFn = extern "C" fn(*mut u8, u32, *mut u32, Handle, u32) -> c_int;
/// SetProcessDefaultCpuSets / SetThreadSelectedCpuSets (C's chome_set_fn).
pub type SetFn = extern "C" fn(Handle, *const u32, u32) -> c_int;
