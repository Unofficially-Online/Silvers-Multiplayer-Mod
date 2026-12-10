//! The stub page's layout, the census record and the side table's bucket (C: gravidar_shadow/types.h).
use x4::{Address, AtomicI64};

/// Bytes of the stub page (C's GSHADOW_PAGE).
pub const PAGE_BYTES: usize = 0x1000;
/// The refresh's stub on the page: `jmp [rip]` to the lookup hook (C's GSHADOW_READ_STUB).
pub const READ_STUB: u32 = 0x00;
/// The create path's stub: it calls the replacing hook and redoes the displaced store (C's GSHADOW_CREATE_STUB).
pub const CREATE_STUB: u32 = 0x40;
/// Bytes of the create path's stub (C's GSHADOW_CREATE_STUB_SIZE).
pub const CREATE_STUB_BYTES: u32 = 39;
/// The lookup entry's stub: `jmp [rip]` to the census hook (C's GSHADOW_ENTRY_STUB).
pub const ENTRY_STUB: u32 = 0x80;
/// The trampoline: X4's first instruction, then `jmp [rip]` back into the lookup (C's GSHADOW_TRAMPOLINE).
pub const TRAMPOLINE: u32 = 0xa0;
/// Bytes of our code at the page's start (C's GSHADOW_CODE).
pub const CODE_BYTES: usize = 0xc0;
/// Slots of the census table, a power of two (C's GSHADOW_CENSUS).
pub const CENSUS: usize = 64;
/// The verify runs every this many windows (C's GSHADOW_VERIFY_EVERY).
pub const VERIFY_EVERY: u64 = 4;
/// Buckets of the side table (C's GSHADOW_BUCKETS).
pub const BUCKETS: usize = 16384;
/// A rel32 from a site to the page keeps this margin from the 32-bit limits (C's 0x2000 in gshadow_reach).
pub const REACH_MARGIN: i64 = 0x2000;
/// X4's bytes at the create site: mov dword [rsp+0x20],0x10 (C's gshadow_create_original).
pub const CREATE_ORIGINAL: [u8; 8] = [0xc7, 0x44, 0x24, 0x20, 0x10, 0, 0, 0];
/// The lookup's first instruction, mov [rsp+8],rbx (C's gshadow_entry_head).
pub const ENTRY_HEAD: [u8; 5] = [0x48, 0x89, 0x5c, 0x24, 0x08];
/// What slot 2 of the active unit's vtable holds: mov al,1; ret.
pub const RETURN_TRUE_BYTES: [u8; 3] = [0xb0, 0x01, 0xc3];

/// X4's unit lookup (worker, id) -> unit (C's gshadow_lookup_fn).
pub type LookupFn = extern "C" fn(*mut core::ffi::c_void, u64) -> *mut core::ffi::c_void;

/// One caller of the lookup seen by the census (C's gshadow_census_t), every field Interlocked.
#[repr(C)]
pub struct Census {
    /// (caller's 9.00 RVA << 3 | thread class) + 1; 0 free.
    pub key: AtomicI64,
    /// Calls by that caller.
    pub calls: AtomicI64,
    /// Of them, calls that found an active unit.
    pub active: AtomicI64,
}
x4::cell_struct!(Census { key, calls, active });

impl Census {
    /// A free slot.
    pub const fn new() -> Self {
        Census { key: AtomicI64::new(0), calls: AtomicI64::new(0), active: AtomicI64::new(0) }
    }
}

/// One bucket of the side table (C's gshadow_bucket): the kept C links and finds entries in it.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Bucket {
    /// The window generation its list belongs to.
    pub generation: u32,
    /// Padding, as C's.
    pub pad: u32,
    /// The first entry (C's gshadow_entry *).
    pub head: Address,
}
x4::plain_struct!(Bucket { generation, pad, head });
