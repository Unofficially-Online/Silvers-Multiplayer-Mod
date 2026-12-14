//! Traffic signal's numbers: the lock kinds, the stub page and its data record (C: traffic_signal/types.h; the
//! site table itself stays C there, the tests read it).

/// The lock sits at rsi.
pub const RSI: u32 = 0;
/// The lock sits at rax.
pub const RAX: u32 = 1;
/// The lock sits at r14.
pub const R14: u32 = 2;
/// The lock sits at r15.
pub const R15: u32 = 3;
/// The view caches' lock (a global of X4's).
pub const VIEW: u32 = 4;
/// The sites (TSIG_SITES).
pub const SITES: usize = 13;
/// The stubs' page; behind it, on a page of its own, the slots and the counters (TSIG_PAGE).
pub const PAGE: usize = 0x1000;
/// One stub's bytes (TSIG_STRIDE).
pub const STRIDE: usize = 0x40;
/// The most bytes of a release compared in front of a call (TSIG_BEFORE).
pub const BEFORE: usize = 18;
/// A site's `call [rip+d32]`: the bytes the switch writes.
pub const CALL: usize = 6;
/// `call [rip+d32]`'s opcode bytes.
pub const CALL_HEAD: [u8; 2] = [0xff, 0x15];
/// The CRITICAL_SECTION's LockCount (-1 when free), from the section's start.
pub const LOCK_COUNT: usize = 8;
/// From the lock (the reader count) to its CRITICAL_SECTION's LockCount in X4's record: count, section +8.
pub const LOCK_COUNT_FROM_LOCK: u8 = 0x10;
/// The view lock's release with a short jump over the call (bytes before the call).
pub const VIEW_SHORT: usize = 20;
/// Switch tries while a thread stands in the call.
pub const SWITCH_ATTEMPTS: u32 = 200;
/// The stubs' `cmp dword [lock+0x10],-1` per register kind (rsi, rax: 4 bytes; r14, r15: 5).
pub const TESTS: [[u8; 5]; 4] = [
    [0x83, 0x7e, LOCK_COUNT_FROM_LOCK, 0xff, 0],
    [0x83, 0x78, LOCK_COUNT_FROM_LOCK, 0xff, 0],
    [0x41, 0x83, 0x7e, LOCK_COUNT_FROM_LOCK, 0xff],
    [0x41, 0x83, 0x7f, LOCK_COUNT_FROM_LOCK, 0xff],
];

/// The record behind the stubs (C's tsig_data): each site's slot (its stub), X4's SetEvent, the counts.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Data {
    /// Site i's `call [slot]` target: its stub.
    pub slot: [usize; SITES],
    /// SetEvent, where the stubs jump when a writer waits.
    pub set_event: usize,
    /// Signals left out (a free lock), counted by the stubs.
    pub spared: u64,
    /// Signals made, counted by the stubs.
    pub signalled: u64,
}
x4::plain_struct!(Data { slot, set_event, spared, signalled });

/// The slot of site i in the record.
pub const SLOTS: usize = core::mem::offset_of!(Data, slot);
/// SetEvent's word in the record.
pub const SET_EVENT: usize = core::mem::offset_of!(Data, set_event);
/// The spared count in the record.
pub const SPARED: usize = core::mem::offset_of!(Data, spared);
/// The signalled count in the record.
pub const SIGNALLED: usize = core::mem::offset_of!(Data, signalled);
